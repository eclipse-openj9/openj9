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

#ifndef REACHABILITYFENCESINKING_INCL
#define REACHABILITYFENCESINKING_INCL

#include <stdint.h>
#include "env/TRMemory.hpp"
#include "infra/List.hpp"
#include "infra/TRlist.hpp"
#include "optimizer/Optimization.hpp"
#include "optimizer/OptimizationManager.hpp"

class TR_RegionStructure;
class TR_Structure;

namespace TR {
class Block;
class Node;
class TreeTop;
} // namespace TR

namespace TR {

/**
 * @class ReachabilityFenceSinking
 * @brief Moves java.lang.ref.Reference.reachabilityFence() calls with a loop invariant
 *        argument out of loops.
 *
 * A reachabilityFence call inside a loop is an opaque call that blocks other loop
 * optimizations, yet it only has to keep its (loop invariant) argument for the duration
 * of the loop. For every natural loop, this pass:
 *
 *  1. looks for reachabilityFence calls in the loop,
 *  2. for each of them checks whether the argument is loop invariant (either directly
 *     invariant or defined by a single store / privatized inlined argument whose value
 *     is invariant, so that the argument can be safely re-evaluated on every exit),
 *  3. removes the invariant calls from the loop, and
 *  4. places one copy of the call per distinct argument on every loop exit:
 *       - at the start of the target of a normal exit edge (the edge is split if the
 *         target is also reachable from outside of the loop),
 *       - before the return/athrow of a block that leaves the loop through the CFG exit,
 *       - at the start of a catch block that is the target of an exception edge from the
 *         loop, if all the predecessors of the catch block are in the loop.
 *
 * A catch block with a predecessor outside of the loop may be reached from a path on
 * which the argument is not defined, so a fence placed in it could use an undefined
 * value. The exception edge from the loop is split instead: the new catch block catches
 * the same exceptions, executes the fences and rethrows to the original catch block.
 * Loops without any exit are left untouched.
 *
 * Exception edges that leave the method (edges to the CFG exit) are redirected to a new
 * cold catch-all block that saves the exception, executes the fences, and rethrows to the
 * CFG exit. Exception edges to OSR catch blocks are ignored: the interpreter resumes
 * inside the loop and executes the fences in the bytecodes.
 *
 * Loops are processed innermost first, so a fence that lands on an exit of an inner loop
 * that is itself inside an outer loop can be sunk again out of the outer loop.
 */
class ReachabilityFenceSinking : public TR::Optimization {
public:
    ReachabilityFenceSinking(TR::OptimizationManager *manager)
        : TR::Optimization(manager)
    {}

    static TR::Optimization *create(TR::OptimizationManager *manager)
    {
        return new (manager->allocator()) ReachabilityFenceSinking(manager);
    }

    virtual int32_t perform();
    virtual const char *optDetailString() const throw();

private:
    typedef TR::list<TR_RegionStructure *, TR::Region &> LoopList;
    typedef TR::list<TR::TreeTop *, TR::Region &> TreeTopList;

    /// Collects the natural loops below \p structure, innermost loops first.
    void collectLoops(TR_Structure *structure, LoopList &loops);

    /// Returns true if the IL was changed.
    bool sinkFencesOutOfLoop(TR_RegionStructure *loop);

    /// Inserts a copy of every tree in \p fenceTrees after \p insertAfter, preserving
    /// their order.
    void insertFences(TR::TreeTop *insertAfter, TreeTopList &fenceTrees);
};

} // namespace TR

#endif
