/*******************************************************************************
 * Copyright IBM Corp. and others 2025
 *
 * This program and the accompanying materials are made available under
 * the terms of the Eclipse Public License 2.0 which accompanies this
 * distribution and is available at https://www.eclipse.org/legal/epl-2.0/
 * or the Apache License, Version 2.0 which accompanies this distribution and
 * is available at https://www.apache.org/licenses/LICENSE-2.0.
 *
 * This Source Code may also be made available under the following
 * Secondary Licenses when the conditions for such availability set
 * forth in the Eclipse Public License, v. 2.0 are satisfied: GNU
 * General Public License, version 2 with the GNU Classpath
 * Exception [1] and GNU General Public License, version 2 with the
 * OpenJDK Assembly Exception [2].
 *
 * [1] https://www.gnu.org/software/classpath/license.html
 * [2] https://openjdk.org/legal/assembly-exception.html
 *
 * SPDX-License-Identifier: EPL-2.0 OR Apache-2.0 OR GPL-2.0-only WITH Classpath-exception-2.0 OR GPL-2.0-only WITH OpenJDK-assembly-exception-1.0
 *******************************************************************************/

#include "optimizer/ReachabilityFenceSinking.hpp"

#include <stdint.h>
#include "codegen/RecognizedMethods.hpp"
#include "compile/Compilation.hpp"
#include "compile/SymbolReferenceTable.hpp"
#include "env/StackMemoryRegion.hpp"
#include "env/TRMemory.hpp"
#include "il/Block.hpp"
#include "il/MethodSymbol.hpp"
#include "il/Node.hpp"
#include "il/Node_inlines.hpp"
#include "il/Symbol.hpp"
#include "il/SymbolReference.hpp"
#include "il/TreeTop.hpp"
#include "il/TreeTop_inlines.hpp"
#include "infra/BitVector.hpp"
#include "infra/Cfg.hpp"
#include "infra/CfgEdge.hpp"
#include "infra/CfgNode.hpp"
#include "infra/List.hpp"
#include "optimizer/Optimization_inlines.hpp"
#include "optimizer/Optimizer.hpp"
#include "optimizer/Structure.hpp"
#include "optimizer/TransformUtil.hpp"
#include "optimizer/UseDefInfo.hpp"
#include "ras/Logger.hpp"

namespace {

enum PlacementKind {
    /// Insert before the last tree (the return or athrow) of block _from.
    BeforeLastTree,
    /// Insert at the start of block _to.
    StartOfBlock,
    /// Split the edge _from -> _to and insert at the start of the new block. For an
    /// exception edge the new block is a catch block that rethrows to _to.
    SplitEdge,
    /// Redirect the exception edge _edge (_from -> cfg->getEnd()) to a new catch-all
    /// block that saves the exception, runs the fences, and rethrows to cfg->getEnd().
    CatchEnd
};

struct Placement {
    PlacementKind _kind;
    TR::Block *_from;
    TR::Block *_to;
    TR::CFGEdge *_edge;
};

typedef TR::list<Placement, TR::Region &> PlacementList;

/**
 * Returns the reachabilityFence call node if \p root is
 *    treetop
 *       call java/lang/ref/Reference.reachabilityFence(Ljava/lang/Object;)V
 *          <argument>
 * or a call node that is itself the root of the tree. Returns NULL otherwise.
 */
TR::Node *getReachabilityFenceCall(TR::Node *root)
{
    TR::Node *node = root;
    if (node->getOpCodeValue() == TR::treetop && node->getNumChildren() == 1)
        node = node->getFirstChild();

    if (!node->getOpCode().isCall() || node->getNumChildren() != 1)
        return NULL;

    TR::Symbol *symbol = node->getSymbol();
    TR::MethodSymbol *methodSymbol = symbol ? symbol->getMethodSymbol() : NULL;
    if (methodSymbol && methodSymbol->getRecognizedMethod() == TR::java_lang_ref_Reference_reachabilityFence)
        return node;

    return NULL;
}

/**
 * The fences can be placed at the start of \p block, instead of splitting the edge into
 * it, only if all the ways to reach the block are from inside of the loop. Otherwise
 * the fence would be executed on paths that never went through the loop.
 */
bool allPredecessorsInLoop(TR::Block *block, TR_BitVector &inLoop)
{
    if (!block->getExceptionPredecessors().empty())
        return false;

    for (auto e = block->getPredecessors().begin(); e != block->getPredecessors().end(); ++e) {
        if (!inLoop.get((*e)->getFrom()->getNumber()))
            return false;
    }

    return true;
}

/**
 * A catch block that is a loop exit can receive fences directly only if all of its
 * predecessors are in the loop. A catch block that can also be reached on a path that
 * does not go through the loop could see an undefined argument, so in that case the
 * exception edge is split instead: the new catch block has a single predecessor.
 */
bool allCatchPredecessorsInLoop(TR::Block *block, TR_BitVector &inLoop)
{
    for (auto e = block->getPredecessors().begin(); e != block->getPredecessors().end(); ++e) {
        if (!inLoop.get((*e)->getFrom()->getNumber()))
            return false;
    }

    for (auto e = block->getExceptionPredecessors().begin(); e != block->getExceptionPredecessors().end(); ++e) {
        if (!inLoop.get((*e)->getFrom()->getNumber()))
            return false;
    }

    return true;
}

/**
 * Tree after which new trees can be inserted at the start of \p block. For a catch block
 * whose first tree loads the exception object, this is that tree, so that the exception
 * object is consumed before anything else is evaluated.
 */
TR::TreeTop *startInsertionPoint(TR::Block *block, TR::Compilation *comp)
{
    TR::TreeTop *entry = block->getEntry();

    if (!block->isCatchBlock())
        return entry;

    TR::TreeTop *first = entry->getNextTreeTop();
    if (first == block->getExit())
        return entry;

    TR::Node *node = first->getNode();
    if (node->getOpCodeValue() == TR::treetop || node->getOpCode().isStoreDirect())
        node = node->getFirstChild();

    if (node->getOpCode().isLoadVarDirect()
        && node->getSymbolReference() == comp->getSymRefTab()->findOrCreateExcpSymbolRef())
        return first;

    return entry;
}

bool isSupportedInvariantArg(TR::Node *node, TR_RegionStructure *loop)
{
    if (!node || !loop->isExprInvariant(node))
        return false;

    if (node->getOpCode().isLoadVarDirect() || node->getOpCode().isLoadConst()
        || node->getOpCodeValue() == TR::loadaddr)
        return true;

    if (node->getOpCodeValue() == TR::aloadi && node->getNumChildren() == 1
        && node->getFirstChild()->getOpCodeValue() == TR::aload)
        return true;

    return false;
}

/**
 * Resolves \p node into a loop-invariant expression if possible:
 * 1. A supported loop-invariant tree in \p loop (direct load, constant, loadaddr,
 *    or aloadi (aload base)).
 * 2. A direct load of an auto/parm reached by a single definition, which is a direct
 *    store inside \p loop whose RHS is a supported loop-invariant tree.
 * Returns a duplicate of the resolved invariant tree, or NULL otherwise.
 */
TR::Node *resolveInvariantArgument(TR_RegionStructure *loop, TR::Node *node, TR_BitVector &inLoop,
    TR::Compilation *comp)
{
    if (!node)
        return NULL;

    if (isSupportedInvariantArg(node, loop))
        return node->duplicateTree();

    if (node->getOpCode().isLoadVarDirect() && node->getSymbol()->isAutoOrParm()) {
        TR_UseDefInfo *useDefInfo = comp->getOptimizer()->getUseDefInfo();
        if (useDefInfo) {
            int32_t useIndex = node->getUseDefIndex();
            if (useIndex && useDefInfo->isUseIndex(useIndex)) {
                TR_UseDefInfo::BitVector defs(comp->allocator());
                if (useDefInfo->getUseDef(defs, useIndex) && (defs.PopulationCount() == 1)) {
                    TR_UseDefInfo::BitVector::Cursor cursor(defs);
                    cursor.SetToFirstOne();
                    int32_t defIndex = cursor;
                    if (defIndex >= useDefInfo->getFirstRealDefIndex()) {
                        TR::Node *defNode = useDefInfo->getNode(defIndex);
                        TR::TreeTop *defTree = useDefInfo->getTreeTop(defIndex);
                        if (defNode && defNode->getOpCode().isStoreDirect() && defNode->getNumChildren() > 0 && defTree
                            && inLoop.get(defTree->getEnclosingBlock()->getNumber())) {
                            TR::Node *rhs = defNode->getFirstChild();
                            if (isSupportedInvariantArg(rhs, loop))
                                return rhs->duplicateTree();
                        }
                    }
                }
            }
        }
    }

    return NULL;
}

} // anonymous namespace

int32_t TR::ReachabilityFenceSinking::perform()
{
    if (!comp()->mayHaveLoops())
        return 0;

    TR_Structure *rootStructure = comp()->getFlowGraph()->getStructure();
    if (!rootStructure) {
        logprints(trace(), comp()->log(), "No structure, skipping reachabilityFence sinking\n");
        return 0;
    }

    TR::StackMemoryRegion stackMemoryRegion(*trMemory());

    LoopList loops(trMemory()->currentStackRegion());
    collectLoops(rootStructure, loops);

    bool changed = false;
    for (auto it = loops.begin(); it != loops.end(); ++it) {
        if (sinkFencesOutOfLoop(*it))
            changed = true;
    }

    // The invariance information of a region lives in stack memory. It is computed
    // while this pass runs, so it must not outlive the stack region of the pass.
    for (auto it = loops.begin(); it != loops.end(); ++it)
        (*it)->resetInvariance();

    if (changed) {
        optimizer()->setUseDefInfo(NULL);
        optimizer()->setValueNumberInfo(NULL);
    }

    return changed ? 1 : 0;
}

void TR::ReachabilityFenceSinking::collectLoops(TR_Structure *structure, LoopList &loops)
{
    TR_RegionStructure *region = structure->asRegion();
    if (!region)
        return;

    // Inner loops first
    TR_RegionStructure::Cursor si(*region);
    for (TR_StructureSubGraphNode *node = si.getCurrent(); node != NULL; node = si.getNext())
        collectLoops(node->getStructure(), loops);

    if (region->getParent() && region->isNaturalLoop())
        loops.push_back(region);
}

bool TR::ReachabilityFenceSinking::sinkFencesOutOfLoop(TR_RegionStructure *loop)
{
    OMR::Logger *log = comp()->log();
    TR::CFG *cfg = comp()->getFlowGraph();
    TR::Region &region = trMemory()->currentStackRegion();

    // Do not trust invariance information computed earlier, it may be stale.
    // Invariant symbols will be computed lazily on demand when isExprInvariant()
    // or isSymbolRefInvariant() is queried.
    loop->resetInvariance();

    TR_ScratchList<TR::Block> blocksInLoop(trMemory());
    loop->getBlocks(&blocksInLoop);

    TR_BitVector inLoop(region);
    ListIterator<TR::Block> blocksIt(&blocksInLoop);
    for (TR::Block *block = blocksIt.getFirst(); block != NULL; block = blocksIt.getNext())
        inLoop.set(block->getNumber());

    // Find the fences with a loop invariant argument.
    TreeTopList fenceTrees(region); // every fence to remove from the loop
    TreeTopList templates(region); // one fence per distinct argument
    TR::list<TR::Node *, TR::Region &> templateArgs(region);

    for (TR::Block *block = blocksIt.getFirst(); block != NULL; block = blocksIt.getNext()) {
        for (TR::TreeTop *tt = block->getEntry()->getNextTreeTop(); tt != block->getExit(); tt = tt->getNextTreeTop()) {
            TR::Node *call = getReachabilityFenceCall(tt->getNode());
            if (!call)
                continue;

            TR::Node *argument = call->getFirstChild();
            TR::Node *invArg = resolveInvariantArgument(loop, argument, inLoop, comp());
            if (!invArg) {
                logprintf(trace(), log, "Loop %d: argument %p of reachabilityFence %p in block_%d is not invariant\n",
                    loop->getNumber(), argument, call, block->getNumber());
                continue;
            }

            fenceTrees.push_back(tt);

            bool alreadySeen = false;
            for (auto it = templateArgs.begin(); it != templateArgs.end(); ++it) {
                if (optimizer()->areNodesEquivalent(*it, invArg)) {
                    alreadySeen = true;
                    break;
                }
            }

            if (!alreadySeen) {
                templateArgs.push_back(invArg);
                TR::Node *fenceCall = call->duplicateTree();
                fenceCall->setChild(0, invArg->duplicateTree());
                TR::TreeTop *fenceTree = TR::TreeTop::create(comp(), TR::Node::create(TR::treetop, 1, fenceCall));
                templates.push_back(fenceTree);
            }
        }
    }

    if (fenceTrees.empty())
        return false;

    // Find the loop exits. Nothing is changed until all of them are known to be usable.
    //
    PlacementList placements(region);
    TR_BitVector placedBeforeLastTree(region);
    TR_BitVector placedAtStart(region);

    for (TR::Block *block = blocksIt.getFirst(); block != NULL; block = blocksIt.getNext()) {
        for (auto e = block->getSuccessors().begin(); e != block->getSuccessors().end(); ++e) {
            TR::CFGNode *successor = (*e)->getTo();

            if (successor == cfg->getEnd()) {
                // The block returns or throws out of the method
                if (!placedBeforeLastTree.get(block->getNumber())) {
                    placedBeforeLastTree.set(block->getNumber());
                    Placement placement = { BeforeLastTree, block, NULL, NULL };
                    placements.push_back(placement);
                }
                continue;
            }

            TR::Block *to = toBlock(successor);
            if (inLoop.get(to->getNumber()))
                continue;

            if (allPredecessorsInLoop(to, inLoop)) {
                if (!placedAtStart.get(to->getNumber())) {
                    placedAtStart.set(to->getNumber());
                    Placement placement = { StartOfBlock, NULL, to, NULL };
                    placements.push_back(placement);
                }
            } else {
                Placement placement = { SplitEdge, block, to, NULL };
                placements.push_back(placement);
            }
        }

        for (auto e = block->getExceptionSuccessors().begin(); e != block->getExceptionSuccessors().end(); ++e) {
            TR::CFGNode *successor = (*e)->getTo();

            if (successor == cfg->getEnd()) {
                Placement placement = { CatchEnd, block, NULL, *e };
                placements.push_back(placement);
                continue;
            }

            TR::Block *catchBlock = toBlock(successor);
            if (inLoop.get(catchBlock->getNumber()))
                continue;

            // The interpreter resumes in the loop after an OSR transition and runs the
            // original fences, so no fence is needed in an OSR catch block
            if (catchBlock->isOSRCatchBlock())
                continue;

            if (!allCatchPredecessorsInLoop(catchBlock, inLoop)) {
                // Split the exception edge: the new catch block catches the same exceptions,
                // runs the fences and rethrows to the original handler
                Placement placement = { SplitEdge, block, catchBlock, NULL };
                placements.push_back(placement);
                continue;
            }

            if (!placedAtStart.get(catchBlock->getNumber())) {
                placedAtStart.set(catchBlock->getNumber());
                Placement placement = { StartOfBlock, NULL, catchBlock, NULL };
                placements.push_back(placement);
            }
        }
    }

    if (placements.empty()) {
        logprintf(trace(), log, "Loop %d has no exits, leaving the loop unchanged\n", loop->getNumber());
        return false;
    }

    if (!performTransformation(comp(),
            "%s Sinking %d reachabilityFence call(s) with %d distinct argument(s) out of loop %d into %d exit(s)\n",
            optDetailString(), (int32_t)fenceTrees.size(), (int32_t)templates.size(), loop->getNumber(),
            (int32_t)placements.size()))
        return false;

    // Place the fences on the exits. The templates are still intact, they are removed
    // from the loop afterwards.
    //
    for (auto it = placements.begin(); it != placements.end(); ++it) {
        TR::TreeTop *insertAfter = NULL;

        switch (it->_kind) {
            case BeforeLastTree: {
                TR::TreeTop *lastTree = it->_from->getLastRealTreeTop();
                insertAfter = (lastTree == it->_from->getEntry()) ? lastTree : lastTree->getPrevTreeTop();
                logprintf(trace(), log, "\tPlacing fences before the last tree of block_%d\n", it->_from->getNumber());
                break;
            }
            case StartOfBlock:
                insertAfter = startInsertionPoint(it->_to, comp());
                logprintf(trace(), log, "\tPlacing fences at the start of block_%d\n", it->_to->getNumber());
                break;
            case SplitEdge: {
                TR::Block *newBlock = it->_from->splitEdge(it->_from, it->_to, comp());
                insertAfter = newBlock->getEntry();
                logprintf(trace(), log, "\tPlacing fences in new block_%d on edge block_%d -> block_%d\n",
                    newBlock->getNumber(), it->_from->getNumber(), it->_to->getNumber());
                break;
            }
            case CatchEnd: {
                TR::SymbolReferenceTable *symRefTab = comp()->getSymRefTab();
                TR::Block *from = it->_from;
                TR::Node *exitNode = from->getExit()->getNode();
                TR::Block *catchBlock = TR::Block::createEmptyBlock(exitNode, comp(), UNKNOWN_COLD_BLOCK_COUNT, from);
                catchBlock->setIsCold();
                catchBlock->setHandlerInfo(0, comp()->getInlineDepth(), 0, comp()->getCurrentMethod(), comp());

                TR::SymbolReference *tempSymRef = symRefTab->createTemporary(comp()->getMethodSymbol(), TR::Address);
                TR::Node *excpNode
                    = TR::Node::createWithSymRef(exitNode, TR::aload, 0, symRefTab->findOrCreateExcpSymbolRef());
                TR::TreeTop *storeTree
                    = TR::TreeTop::create(comp(), TR::Node::createWithSymRef(TR::astore, 1, 1, excpNode, tempSymRef));
                catchBlock->append(storeTree);

                TR::Node *tempLoad = TR::Node::createWithSymRef(exitNode, TR::aload, 0, tempSymRef);
                TR::TreeTop *athrowTree = TR::TreeTop::create(comp(),
                    TR::Node::createWithSymRef(TR::athrow, 1, 1, tempLoad,
                        symRefTab->findOrCreateAThrowSymbolRef(comp()->getMethodSymbol())));
                catchBlock->append(athrowTree);

                TR::TreeTop *lastTreeTop = comp()->getMethodSymbol()->getLastTreeTop();
                TR::TreeTop *nextTreeTop = lastTreeTop->getNextTreeTop();
                lastTreeTop->join(catchBlock->getEntry());
                catchBlock->getExit()->join(nextTreeTop);

                cfg->addNode(catchBlock, from->getCommonParentStructureIfExists(toBlock(cfg->getEnd()), cfg));
                cfg->removeEdge(it->_edge);
                cfg->addExceptionEdge(from, catchBlock);
                cfg->addEdge(catchBlock, cfg->getEnd());

                insertAfter = storeTree;
                logprintf(trace(), log, "\tPlacing fences in new catch block_%d on exception edge block_%d -> exit\n",
                    catchBlock->getNumber(), from->getNumber());
                break;
            }
        }

        insertFences(insertAfter, templates);
    }

    for (auto it = fenceTrees.begin(); it != fenceTrees.end(); ++it) {
        logprintf(trace(), log, "\tRemoving reachabilityFence in node %p from the loop\n", (*it)->getNode());
        TR::TransformUtil::removeTree(comp(), *it);
    }

    // The loop, and the loops containing it, have changed
    for (TR_RegionStructure *r = loop; r != NULL; r = r->getParent())
        r->resetInvariance();

    return true;
}

void TR::ReachabilityFenceSinking::insertFences(TR::TreeTop *insertAfter, TreeTopList &fenceTrees)
{
    TR::CFG *cfg = comp()->getFlowGraph();

    for (auto it = fenceTrees.begin(); it != fenceTrees.end(); ++it) {
        TR::TreeTop *fence = TR::TreeTop::create(comp(), (*it)->getNode()->duplicateTree());
        TR::Node *arg = fence->getNode()->getFirstChild()->getFirstChild();

        if (arg->getOpCodeValue() == TR::aloadi) {
            TR::Node *base = arg->getFirstChild();
            TR::Block *block = insertAfter->getEnclosingBlock();
            TR::Block *joinBlock = block->split(insertAfter->getNextTreeTop(), cfg, true /* fixupCommoning */,
                true /* copyExceptionSuccessors */);

            TR::Node *ifBase = base->duplicateTree();
            ifBase->setIsNonNull(false);
            TR::Node *nullNode = TR::Node::aconst(base, 0);
            TR::Node *ifNode = TR::Node::createif(TR::ifacmpeq, ifBase, nullNode, joinBlock->getEntry());
            TR::TreeTop *ifTree = TR::TreeTop::create(comp(), ifNode);
            insertAfter->insertAfter(ifTree);

            TR::Block *fenceBlock = TR::Block::createEmptyBlock(ifNode, comp(), block->getFrequency(), block);
            if (block->isCold())
                fenceBlock->setIsCold();

            block->getExit()->join(fenceBlock->getEntry());
            fenceBlock->getExit()->join(joinBlock->getEntry());
            cfg->addNode(fenceBlock, block->getParentStructureIfExists(cfg));
            cfg->addEdge(block, fenceBlock);
            cfg->addEdge(fenceBlock, joinBlock);

            fenceBlock->append(fence);
            insertAfter = joinBlock->getEntry();
        } else {
            insertAfter->insertAfter(fence);
            insertAfter = fence;
        }
    }
}

const char *TR::ReachabilityFenceSinking::optDetailString() const throw() { return "O^O REACHABILITY FENCE SINKING: "; }
