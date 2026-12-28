/*******************************************************************************
 * Copyright IBM Corp. and others 2000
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

#include <limits.h>
#include <algorithm>
#include "codegen/CodeGenerator.hpp"
#include "compile/InlineBlock.hpp"
#include "compile/Method.hpp"
#include "compile/TRResolvedMethod.hpp"
#if defined(J9VM_OPT_JITSERVER)
#include "env/j9methodServer.hpp"
#endif /* defined(J9VM_OPT_JITSERVER) */
#include "env/VMJ9.h"
#include "il/Node.hpp"
#include "il/Node_inlines.hpp"
#include "il/ParameterSymbol.hpp"
#include "il/TreeTop.hpp"
#include "il/TreeTop_inlines.hpp"
#include "optimizer/PreExistence.hpp"
#include "optimizer/J9CallGraph.hpp"
#include "optimizer/J9EstimateCodeSize.hpp"
#include "optimizer/InterpreterEmulator.hpp"
#include "ras/Logger.hpp"
#include "ras/LogTracer.hpp"
#include "runtime/J9Profiler.hpp"

// Empirically determined value
const float TR_J9EstimateCodeSize::STRING_COMPRESSION_ADJUSTMENT_FACTOR = 0.75f;

// There was no analysis done to determine this factor. It was chosen by intuition.
const float TR_J9EstimateCodeSize::METHOD_INVOKE_ADJUSTMENT_FACTOR = 0.20f;

// Empirically determined value
const float TR_J9EstimateCodeSize::CONST_ARG_IN_CALLEE_ADJUSTMENT_FACTOR = 0.75f;

#define DEFAULT_KNOWN_OBJ_WEIGHT 10

#define DEFAULT_FREQ_CUTOFF 40

#define FREQ_CUTOFF_INTERPRETED_HOTANDABOVE 700

#define FREQ_CUTOFF_INTERPRETED_WARM 50

#define DEFAULT_GRACE_INLINING_THRESHOLD 100

#define DEFAULT_ANALYZED_ALLOWANCE_FACTOR 2

#define DEFAULT_FORCEINLINE_MULTIPLIER 5

/*
DEFINEs are ugly in general, but putting
   if (tracer)
      heuristicTrace(...)
everywhere in this class seems to be a much worse idea.
Unfortunately, C++98 doesn't have a good way to forward varargs
except for using a DEFINE
*/

#define heuristicTraceIfTracerIsNotNull(r, ...) \
    if (r) {                                    \
        if ((r)->heuristicLevel()) {            \
            (r)->alwaysTraceM(__VA_ARGS__);     \
        }                                       \
    }

class NeedsPeekingHeuristic {
public:
    static const int default_distance = 25;
    static const int NUM_LOADS = 4;

    NeedsPeekingHeuristic(TR_CallTarget *calltarget, TR_J9ByteCodeIterator &bci, TR::ResolvedMethodSymbol *methodSymbol,
        TR::Compilation *comp, int d = default_distance)
        : _hasArgumentsInfo(false)
        , _size(0)
        , _bci(bci)
        , _distance(d)
        , _numOfArgs(0)
        , _needsPeeking(false)
        , _tracer(0)
    {
        TR_PrexArgInfo *argInfo = calltarget->_ecsPrexArgInfo;
        // no argInfo available for this caller
        if (!argInfo)
            return;

        int i = 0;
        int32_t numParms = methodSymbol->getParameterList().getSize();
        _numOfArgs = numParms;
        ListIterator<TR::ParameterSymbol> parmIt(&methodSymbol->getParameterList());
        for (TR::ParameterSymbol *p = parmIt.getFirst(); p; p = parmIt.getNext(), i++) {
            int32_t len;
            const char *sig = p->getTypeSignature(len);
            if (i >= argInfo->getNumArgs() || // not enough slots in argInfo
                (*sig != 'L') || // primitive arg
                !argInfo->get(i) || // no arg at the i-th slot
                !argInfo->get(i)->getClass() // no classInfo at the i-th slot
            ) {
                continue;
            }

            TR_OpaqueClassBlock *clazz
                = comp->fej9()->getClassFromSignature(sig, len, methodSymbol->getResolvedMethod());
            if (!clazz) {
                continue;
            }

            TR_OpaqueClassBlock *argClass = argInfo->get(i)->getClass();
            // findCallSiteTarget and validateAndPropagateArgsFromCalleeSymbol
            // should take care of incompatible receivers
            // this assertion only checks if the receiver is of the right type
            // there's no harm in propagating other incompatible arguments
            // as soon as one of those becomes a receiver this very same assertion
            // should fire
            TR_ASSERT(comp->fej9()->isInstanceOf(argClass, clazz, true, true, true) == TR_yes || i != 0
                    || !calltarget->_myCallSite->_isIndirectCall,
                "Incompatible receiver should have been handled by findCallSiteTarget");

            // even the arg type propagated from the caller might be not more specific
            // than the type got from callee signature, we should still try to
            // do peeking. if we don't do peeking here, we will lose the chance to propagate
            // the type info to the callsites of this calltarget.
            static const bool keepBogusPeekingCondition = feGetEnv("TR_DisableBogusPeekingCondition") ? false : true;
            if (!keepBogusPeekingCondition
                || clazz != argClass) // if two classes aren't equal it follows that argClass is more specific
                                      // argsClass can either be equal to or a subclass of clazz
                                      // see validateAndPropagateArgsFromCalleeSymbol
            {
                _hasArgumentsInfo = true;
                _argInfo = argInfo;
            }

            /*
            if (comp->fej9()->isInstanceOf (argClass, clazz, true, true, true) == TR_yes)
            {
            if (clazz != argClass)
            _hasArgumentsInfo = true;
            }
            else
            {
            _hasArgumentsInfo = false;
            return;  // _hasArgumentsInfo will be equal to false and no propagation is going to happen
            // because the incoming type information is not compatible
            }
            */
        }
    };

    void setTracer(TR_InlinerTracer *trc)
    {
        _tracer = trc;
        heuristicTraceIfTracerIsNotNull(_tracer,
            "NeedsPeekingHeuristic is initialized with the following values: _hasArgumentsInfo = %d, NUM_LOADS = %d, "
            "_distance =%d, _needsPeeking = %d",
            _hasArgumentsInfo, NUM_LOADS, _distance, _needsPeeking);
    }

    void checkIfThereIsAParmLoadWithinDistance()
    {
        for (int i = 0; i < _size; i++) {
            if (_bci.bcIndex() - _loadIndices[i] <= _distance) {
                heuristicTraceIfTracerIsNotNull(_tracer,
                    "There is a parm load at %d which is within %d of a call at %d. Setting needs peeking to true and "
                    "skipping any further param load check.",
                    _loadIndices[i], _distance, _bci.bcIndex());
                setNeedsPeekingToTrue();
                break;
            }
        }
    };

    void setNeedsPeekingToTrue() { _needsPeeking = true; }

    void processByteCode()
    {
        static const bool disableNPH = feGetEnv("TR_disableNPH") != NULL;
        if (disableNPH || !_hasArgumentsInfo || doPeeking())
            return;
        TR_J9ByteCode bc = _bci.current();
        int slotIndex = -1;
        switch (bc) {
            case J9BCaload0:
                slotIndex = 0;
                break;
            case J9BCaload1:
                slotIndex = 1;
                break;
            case J9BCaload2:
                slotIndex = 2;
                break;
            case J9BCaload3:
                slotIndex = 3;
                break;
            case J9BCaload:
                slotIndex = _bci.nextByte();
                TR_ASSERT(slotIndex >= 0, "a slot shouldn't be negative");
                break;
            case J9BCaloadw:
                slotIndex = _bci.next2Bytes();
                TR_ASSERT(slotIndex >= 0, "a slot shouldn't be negative");
                break;
            case J9BCinvokevirtual:
            case J9BCinvokespecial:
            case J9BCinvokestatic:
            case J9BCinvokeinterface:
            case J9BCinvokedynamic:
            case J9BCinvokehandle:
            case J9BCinvokehandlegeneric:
                checkIfThereIsAParmLoadWithinDistance();
            default:
                break;
        }

        if (slotIndex >= 0) {
            processParameterLoad(slotIndex);
        }
    };

    void processParameterLoad(int slotIndex)
    {
        // This heuristic simply checks if we indeed hit a parameter load (as opposed to an auto)
        // and if we have an argInfo for this slot we would want to propagate
        // Note, _hasArgumentsInfo is checked in processByteCode
        // we should not even reach this code unless we have some PrexInfo
        if (slotIndex < _numOfArgs && _argInfo->get(slotIndex)) {
            heuristicTraceIfTracerIsNotNull(_tracer, "came across of a load of slot %d at %d", slotIndex,
                _bci.bcIndex());
            _loadIndices[_size] = _bci.bcIndex();
            _size = (_size + 1) % NUM_LOADS;
        }
    }

    bool doPeeking() { return _needsPeeking; };

protected:
    int32_t _loadIndices[NUM_LOADS];
    int _size;
    int _numOfArgs;
    int _distance;
    TR_J9ByteCodeIterator &_bci;
    bool _hasArgumentsInfo;
    TR_PrexArgInfo *_argInfo;
    bool _needsPeeking;
    TR_InlinerTracer *_tracer;
};

#undef heuristicTraceIfTracerIsNotNull

void TR_J9EstimateCodeSize::setupNode(TR::Node *node, uint32_t bcIndex, TR_ResolvedMethod *feMethod,
    TR::Compilation *comp)
{
    node->getByteCodeInfo().setDoNotProfile(0);
    node->setByteCodeIndex(bcIndex);
    node->setInlinedSiteIndex(-10);
    node->setMethod(feMethod->getPersistentIdentifier());
}

TR::Block *TR_J9EstimateCodeSize::getBlock(TR::Compilation *comp, TR::Block **blocks, TR_ResolvedMethod *feMethod,
    int32_t i, TR::CFG &cfg)
{
    if (!blocks[i]) {
        TR::TreeTop *startTree = TR::TreeTop::create(comp, TR::Node::create(NULL, TR::BBStart, 0));
        TR::TreeTop *endTree = TR::TreeTop::create(comp, TR::Node::create(NULL, TR::BBEnd, 0));

        startTree->join(endTree);
        blocks[i] = TR::Block::createBlock(startTree, endTree, cfg);

        blocks[i]->setBlockBCIndex(i);
        blocks[i]->setNumber(cfg.getNextNodeNumber());

        setupNode(startTree->getNode(), i, feMethod, comp);
        setupNode(endTree->getNode(), i, feMethod, comp);
        cfg.addNode(blocks[i]);
    }

    return blocks[i];
}

static TR::ILOpCodes convertBytecodeToIL(TR_J9ByteCode bc)
{
    switch (bc) {
        case J9BCifeq:
            return TR::ificmpeq;
        case J9BCifne:
            return TR::ificmpne;
        case J9BCiflt:
            return TR::ificmplt;
        case J9BCifge:
            return TR::ificmpge;
        case J9BCifgt:
            return TR::ificmpgt;
        case J9BCifle:
            return TR::ificmple;
        case J9BCifnull:
            return TR::ifacmpeq;
        case J9BCifnonnull:
            return TR::ifacmpne;
        case J9BCificmpeq:
            return TR::ificmpeq;
        case J9BCificmpne:
            return TR::ificmpne;
        case J9BCificmplt:
            return TR::ificmplt;
        case J9BCificmpge:
            return TR::ificmpge;
        case J9BCificmpgt:
            return TR::ificmpgt;
        case J9BCificmple:
            return TR::ificmple;
        case J9BCifacmpeq:
            return TR::ifacmpeq;
        case J9BCifacmpne:
            return TR::ifacmpne;
        case J9BCtableswitch:
            return TR::table;
        case J9BClookupswitch:
            return TR::lookup;
        case J9BCgoto:
        case J9BCgotow:
            return TR::Goto;
        case J9BCReturnC: /* fall-through */
        case J9BCReturnS: /* fall-through */
        case J9BCReturnB: /* fall-through */
        case J9BCReturnZ: /* fall-through */
        case J9BCgenericReturn:
            return TR::Return;
        case J9BCathrow:
            return TR::athrow;
        default:
            TR_ASSERT(0, "Unsupported conversion for now.");
            return TR::BadILOp;
    }
    return TR::BadILOp;
}

void TR_J9EstimateCodeSize::setupLastTreeTop(TR::Block *currentBlock, TR_J9ByteCode bc, uint32_t bcIndex,
    TR::Block *destinationBlock, TR_ResolvedMethod *feMethod, TR::Compilation *comp)
{
    TR::Node *node = TR::Node::createOnStack(NULL, convertBytecodeToIL(bc), 0);
    TR::TreeTop *tree = TR::TreeTop::create(comp, node);
    setupNode(node, bcIndex, feMethod, comp);
    if (node->getOpCode().isBranch())
        node->setBranchDestination(destinationBlock->getEntry());
    currentBlock->append(tree);
}

// Partial Inlining
bool TR_J9EstimateCodeSize::isInExceptionRange(TR_ResolvedMethod *feMethod, int32_t bcIndex)
{
    int32_t numExceptionRanges = feMethod->numberOfExceptionHandlers();

    if (numExceptionRanges == 0)
        return false;

    int32_t start, end, catchtype;

    for (int32_t i = 0; i < numExceptionRanges; i++) {
        feMethod->exceptionData(i, &start, &end, &catchtype);
        if (bcIndex > start && bcIndex < end)
            return true;
    }
    return false;
}

static bool cameFromArchetypeSpecimen(TR_ResolvedMethod *method)
{
    if (!method)
        return false; // end of recursion
    else if (method->convertToMethod()->isArchetypeSpecimen())
        return true; // Archetypes often call methods that are never called until the archetype is compiled
    else
        return cameFromArchetypeSpecimen(method->owningMethod());
}

bool TR_J9EstimateCodeSize::adjustEstimateForStringCompression(TR_ResolvedMethod *method, int32_t &value, float factor)
{
    const uint16_t classNameLength = method->classNameLength();

    if ((classNameLength == 16 && !strncmp(method->classNameChars(), "java/lang/String", classNameLength))
        || (classNameLength == 22 && !strncmp(method->classNameChars(), "java/lang/StringBuffer", classNameLength))
        || (classNameLength == 23 && !strncmp(method->classNameChars(), "java/lang/StringBuilder", classNameLength))) {
        // A statistical analysis of the number of places certain methods got inlined yielded results which suggest that
        // the following recognized methods incurr several percent worth of increase in compile-time at no benefit to
        // throughput. As such we can save additional compile-time by not making adjustments to these methods.

        if (method->getRecognizedMethod() != TR::java_lang_String_regionMatches
            && method->getRecognizedMethod() != TR::java_lang_String_regionMatches_bool
            && method->getRecognizedMethod() != TR::java_lang_String_equals) {
            value *= factor;

            return true;
        }
    }

    return false;
}

/** \details
 *     The `Method.invoke` API contains a call to `Reflect.getCallerClass()` API which when executed will trigger a
 *     stack walking operation. Performance wise this is quite expensive. The `Reflect.getCallerClass()` API returns
 *     the class of the method which called `Method.invoke`, so if we can promote inlining of `Method.invoke` we can
 *     eliminate the `Reflect.getCallerClass()` call with a simple load, thus avoiding the expensive stack walk.
 */
bool TR_J9EstimateCodeSize::adjustEstimateForMethodInvoke(TR_ResolvedMethod *method, int32_t &value, float factor)
{
    if (method->getRecognizedMethod() == TR::java_lang_reflect_Method_invoke) {
        static const char *factorOverrideChars = feGetEnv("TR_MethodInvokeInlinerFactor");
        static const int32_t factorOverride = (factorOverrideChars != NULL) ? atoi(factorOverrideChars) : 0;
        if (factorOverride != 0) {
            factor = 1.0f / static_cast<float>(factorOverride);
        }

        value *= factor;

        return true;
    }

    return false;
}

bool TR_J9EstimateCodeSize::adjustEstimateForConstArgs(TR_CallTarget *target, int32_t &value, float factor)
{
    static const char *disableConstArgWeightReduction = feGetEnv("TR_disableConstArgWeightReduction");
    if (disableConstArgWeightReduction || !target->_calleeSymbol)
        return false;

    // Weight adjustments performed for load consts or boxed primitive arg types can still be beneficial but
    // may require a different adjustment factor.
    static const char *enableLoadConstArgWeightAdjustment = feGetEnv("TR_enableLoadConstArgWeightAdjustment");

    // Weight reduction by numArgs * 4 is done in TR_MultipleCallTargetInliner::applyArgumentHeuristics, but
    // doing this adjustment this early can have a negative impact on performance in some workloads
    static const char *enableArgCountWeightAdjustment = feGetEnv("TR_enableArgCountWeightAdjustment");

    // This for remaining consistent with TR_MultipleCallTargetInliner::applyArgumentHeuristics
    static const char *envKnownObjWeight = feGetEnv("TR_constClassWeight");
    int32_t knownObjWeight = envKnownObjWeight ? atoi(envKnownObjWeight) : DEFAULT_KNOWN_OBJ_WEIGHT;

    // The less aggressive adjustment factor, which is just the factor increased by 15% is
    // intended to be used in cases where we can distinguish different degree of benefit
    // to be had, with the original factor applied for the more beneficial cases, and the
    // less aggressive factor being applied for the less beneficial cases.

    float lessAggressiveAdjustmentFactor = factor * 1.15f;

    int32_t originalWeight = value;
    TR_LinkHead<TR_ParameterMapping> argMap;
    TR_PrexArgInfo *prexArgInfo = target->_ecsPrexArgInfo;
    if (((TR_J9InlinerPolicy *)_inliner->getPolicy())->validateArguments(target, argMap)) {
        int32_t argIndex = 0;
        for (TR_ParameterMapping *parm = argMap.getFirst(); parm; parm = parm->getNext()) {
            int32_t interimWeight = value;
            TR::Node *parmNode = parm->_parameterNode;
            TR::ParameterSymbol *parmSym = parm->_parmSymbol;
            const char *parmClassName = NULL;
            int32_t parmClassNameLen = 0;
            char *argClassName = NULL;
            TR_PrexArgument *prexArg = NULL;
            if (prexArgInfo)
                prexArg = prexArgInfo->get(argIndex++);

            if (parmSym)
                parmClassName = parmSym->getTypeSignature(parmClassNameLen);

            if (prexArg && prexArg->getClass())
                argClassName = TR::Compiler->cls.classSignature(comp(), prexArg->getClass(), comp()->trMemory());

            if (parmNode->getOpCode().hasSymbolReference() && parmNode->getSymbolReference()->getSymbol()->isStatic()
                && parmNode->getSymbolReference()->getSymbol()->castToStaticSymbol()->isConstString()) {
                value *= factor;
                heuristicTrace(tracer(), "Setting size from %d to %d because arg is constant string.", interimWeight,
                    value);
            } else if (argClassName && parmClassName
                && strncmp(argClassName, parmClassName, parmClassNameLen)
                    != 0 // arg type needs to be more specific than declared type to benefit from weight adjustment
                && strcmp(argClassName, "Ljava/lang/String;") == 0) {
                value *= lessAggressiveAdjustmentFactor;
                heuristicTrace(tracer(), "Setting size from %d to %d because arg is a string.", interimWeight, value);
            } else if (parmNode->getOpCodeValue() == TR::aload && parmNode->getSymbolReference()
                && parmNode->getSymbolReference()->getSymbol()->isConstObjectRef()) {
                value *= factor;
                heuristicTrace(tracer(), "Setting size from %d to %d because arg is const object ref.", interimWeight,
                    value);
            } else if (parmNode->getOpCodeValue() == TR::aloadi && parmNode->getOpCode().hasSymbolReference()
                && parmNode->getSymbolReference() == comp()->getSymRefTab()->findJavaLangClassFromClassSymbolRef()
                && parmNode->getFirstChild() && parmNode->getFirstChild()->getOpCodeValue() == TR::loadaddr
                && parmNode->getFirstChild()->getSymbol()->isStatic()
                && !parmNode->getFirstChild()->getSymbolReference()->isUnresolved()
                && parmNode->getFirstChild()->getSymbol()->isClassObject()) {
                value *= factor;
                heuristicTrace(tracer(), "Setting size from %d to %d because arg is const class ref.", interimWeight,
                    value);
            } else if (argClassName && parmClassName && strncmp(argClassName, parmClassName, parmClassNameLen) != 0
                && strcmp(argClassName, "Ljava/lang/Class;") == 0) {
                value *= lessAggressiveAdjustmentFactor;
                heuristicTrace(tracer(), "Setting size from %d to %d because arg is a class ref.", interimWeight,
                    value);
            } else if (enableLoadConstArgWeightAdjustment && parmNode->getOpCode().isLoadConst()) {
                value *= factor;
                heuristicTrace(tracer(), "Setting size from %d to %d because arg is load const.", interimWeight, value);
            } else if (enableLoadConstArgWeightAdjustment && argClassName && parmClassName
                && strncmp(argClassName, parmClassName, parmClassNameLen) != 0
                && (strcmp(argClassName, "Ljava/lang/Integer;") == 0 || strcmp(argClassName, "Ljava/lang/Long;") == 0
                    || strcmp(argClassName, "Ljava/lang/Byte;") == 0 || strcmp(argClassName, "Ljava/lang/Double;") == 0
                    || strcmp(argClassName, "Ljava/lang/Float;") == 0 || strcmp(argClassName, "Ljava/lang/Short;") == 0
                    || strcmp(argClassName, "Ljava/lang/Boolean;") == 0
                    || strcmp(argClassName, "Ljava/lang/Character;") == 0)) {
                value *= lessAggressiveAdjustmentFactor;
                heuristicTrace(tracer(), "Setting size from %d to %d because arg is boxed primitive type.",
                    interimWeight, value);
            }
            if (prexArg && prexArg->hasKnownObjectIndex()) {
                value = knownObjWeight;
                heuristicTrace(tracer(), "Setting size from %d to %d because arg is known object.", interimWeight,
                    value);
                break;
            }
        }
        if (enableArgCountWeightAdjustment) {
            value -= (argMap.getSize() * 4);
            heuristicTrace(tracer(), "Reduced size estimate to %d (subtract num args * 4)", value);
        }
    }
    if (value < originalWeight)
        return true;
    else
        return false;
}

bool TR_J9EstimateCodeSize::estimateCodeSize(TR_CallTarget *calltarget, TR_CallStack *prevCallStack, bool recurseDown,
    int32_t callerAnalyzedSizeThreshold)
{
    if (realEstimateCodeSize(calltarget, prevCallStack, recurseDown, comp()->trMemory()->currentStackRegion(),
            callerAnalyzedSizeThreshold)) {
        if (_isLeaf && _realSize > 1) {
            heuristicTrace(tracer(), "Subtracting 1 from sizes because _isLeaf is true");
            --_realSize;
            --_analyzedSize;
        }
        return true;
    }

    return false;
}

TR::CFG &TR_J9EstimateCodeSize::processBytecodeAndGenerateCFG(TR_CallTarget *calltarget, TR::Region &cfgRegion,
    TR_J9ByteCodeIterator &bci, NeedsPeekingHeuristic &nph, TR::Block **blocks, flags8_t *flags)
{
    char nameBuffer[1024];
    const char *callerName = NULL;
    if (tracer()->heuristicLevel())
        callerName = comp()->fej9()->sampleSignature(calltarget->_calleeMethod->getPersistentIdentifier(), nameBuffer,
            1024, comp()->trMemory());

    int size = calltarget->_myCallSite->_isIndirectCall ? 5 : 0;

    int32_t maxIndex = bci.maxByteCodeIndex() + 5;

    int32_t *bcSizes = (int32_t *)comp()->trMemory()->allocateStackMemory(maxIndex * sizeof(int32_t));
    memset(bcSizes, 0, maxIndex * sizeof(int32_t));

    bool blockStart = true;

    bool thisOnStack = false;
    bool hasThisCalls = false;
    bool foundNewAllocation = false;

    bool unresolvedSymbolsAreCold = comp()->notYetRunMeansCold();

    TR_ByteCodeInfo newBCInfo;
    newBCInfo.setDoNotProfile(0);
    if (_mayHaveVirtualCallProfileInfo)
        newBCInfo.setCallerIndex(comp()->getCurrentInlinedSiteIndex());

    // PHASE 1:  Bytecode Iteration

    bool callExists = false;
    size = calltarget->_myCallSite->_isIndirectCall ? 5 : 0;
    TR_J9ByteCode bc = bci.first(), nextBC;

#if defined(J9VM_OPT_JITSERVER)
    if (comp()->isOutOfProcessCompilation()) {
        // JITServer optimization:
        // request this resolved method to create all of its callee resolved methods
        // in a single query.
        //
        // If the method is unresolved, return NULL for 2 requests without asking the client,
        // since they are called almost immediately after this request and are unlikely to
        // become resolved.
        //
        // NOTE: first request occurs in the for loop over bytecodes, immediately after this request,
        // second request occurs in InterpreterEmulator::findAndCreateCallsitesFromBytecodes
        auto calleeMethod = static_cast<TR_ResolvedJ9JITServerMethod *>(calltarget->_calleeMethod);
        calleeMethod->cacheResolvedMethodsCallees(2);
    }
#endif /* defined(J9VM_OPT_JITSERVER) */

    for (; bc != J9BCunknown; bc = bci.next()) {
        nph.processByteCode();
        TR_ResolvedMethod *resolvedMethod;
        int32_t cpIndex;
        bool isVolatile, isPrivate, isUnresolvedInCP, resolved;
        TR::DataType type = TR::NoType;
        void *staticAddress;
        uint32_t fieldOffset;

        newBCInfo.setByteCodeIndex(bci.bcIndex());
        int32_t i = bci.bcIndex();

        if (blockStart) //&& calltarget->_calleeSymbol)
        {
            flags[i].set(InterpreterEmulator::BytecodePropertyFlag::bbStart);
            blockStart = false;
            foundNewAllocation = false;
        }

        if (bc == J9BCgenericReturn || bc == J9BCReturnC || bc == J9BCReturnS || bc == J9BCReturnB
            || bc == J9BCReturnZ) {
            if (!calltarget->_calleeMethod->isSynchronized())
                size += 1;
            else
                size += bci.estimatedCodeSize();
        } else
            size += bci.estimatedCodeSize();

        switch (bc) {
            case J9BCificmpeq:
            case J9BCificmpne:
            case J9BCificmplt:
            case J9BCificmpge:
            case J9BCificmpgt:
            case J9BCificmple:
            case J9BCifacmpeq:
            case J9BCifacmpne:
            case J9BCifnull:
            case J9BCifnonnull:
            case J9BCifeq:
            case J9BCifne:
            case J9BCiflt:
            case J9BCifge:
            case J9BCifgt:
            case J9BCifle:
            case J9BCgoto:
            case J9BCgotow:
                flags[i].set(InterpreterEmulator::BytecodePropertyFlag::isBranch);
                flags[i + bci.relativeBranch()].set(InterpreterEmulator::BytecodePropertyFlag::bbStart);
                blockStart = true;
                break;
            case J9BCReturnC:
            case J9BCReturnS:
            case J9BCReturnB:
            case J9BCReturnZ:
            case J9BCgenericReturn:
                flags[i].set(InterpreterEmulator::BytecodePropertyFlag::isBranch);
                blockStart = true;
                break;
            case J9BCnew:
            case J9BCnewarray:
            case J9BCanewarray:
            case J9BCmultianewarray:
                if (calltarget->_calleeSymbol)
                    foundNewAllocation = true;
                flags[i].set(InterpreterEmulator::BytecodePropertyFlag::isUnsanitizeable);
                break;
            case J9BCathrow:
                _foundThrow = true;
                flags[i].set(InterpreterEmulator::BytecodePropertyFlag::isBranch);
                blockStart = true;
                if (!_aggressivelyInlineThrows)
                    flags[i].set(InterpreterEmulator::BytecodePropertyFlag::isCold);
                flags[i].set(InterpreterEmulator::BytecodePropertyFlag::isUnsanitizeable);
                break;
            case J9BCtableswitch: {
                flags[i].set(InterpreterEmulator::BytecodePropertyFlag::isBranch);
                int32_t index = bci.defaultTargetIndex();
                flags[i + bci.nextSwitchValue(index)].set(InterpreterEmulator::BytecodePropertyFlag::bbStart);
                int32_t low = bci.nextSwitchValue(index);
                int32_t high = bci.nextSwitchValue(index) - low + 1;
                for (int32_t j = 0; j < high; ++j)
                    flags[i + bci.nextSwitchValue(index)].set(InterpreterEmulator::BytecodePropertyFlag::bbStart);
                blockStart = true;
                flags[i].set(InterpreterEmulator::BytecodePropertyFlag::isUnsanitizeable);
                break;
            }
            case J9BClookupswitch: {
                flags[i].set(InterpreterEmulator::BytecodePropertyFlag::isBranch);
                int32_t index = bci.defaultTargetIndex();
                flags[i + bci.nextSwitchValue(index)].set(InterpreterEmulator::BytecodePropertyFlag::bbStart);
                int32_t tableSize = bci.nextSwitchValue(index);
                for (int32_t j = 0; j < tableSize; ++j) {
                    index += 4; // match value
                    flags[i + bci.nextSwitchValue(index)].set(InterpreterEmulator::BytecodePropertyFlag::bbStart);
                }
                blockStart = true;
                flags[i].set(InterpreterEmulator::BytecodePropertyFlag::isUnsanitizeable);
                break;
            }
            case J9BCinvokevirtual: {
                if (thisOnStack)
                    hasThisCalls = true;
                cpIndex = bci.next2Bytes();
                auto calleeMethod = (TR_ResolvedJ9Method *)calltarget->_calleeMethod;
                resolvedMethod
                    = calleeMethod->getResolvedPossiblyPrivateVirtualMethod(comp(), cpIndex, true, &isUnresolvedInCP);

                if (resolvedMethod) {
                    TR::RecognizedMethod rm = resolvedMethod->getRecognizedMethod();
                    if (rm == TR::java_util_HashMap_put || rm == TR::java_util_HashMap_get
                        || rm == TR::java_util_concurrent_ConcurrentHashMap_get || rm == TR::java_lang_Object_hashCode
                        || rm == TR::java_lang_reflect_Method_invoke) {
                        nph.setNeedsPeekingToTrue();
                        heuristicTrace(tracer(),
                            "Depth %d: invokevirtual call at bc index %d has Signature %s, enabled peeking for caller "
                            "to propagate prex arg info from caller.",
                            _recursionDepth, i, tracer()->traceSignature(resolvedMethod));
                    }
                }
                /// if (!resolvedMethod || isUnresolvedInCP || resolvedMethod->isCold(comp(), true))
                if ((isUnresolvedInCP && !resolvedMethod) || (resolvedMethod && resolvedMethod->isCold(comp(), true))) {
                    if (tracer()->heuristicLevel()) {
                        if (resolvedMethod) {
                            heuristicTrace(tracer(),
                                "Depth %d: Call at bc index %d is Cold.  Not searching for targets. Signature %s",
                                _recursionDepth, i, tracer()->traceSignature(resolvedMethod));
                        } else {
                            TR::Method *meth = comp()->fej9()->createMethod(comp()->trMemory(),
                                calltarget->_calleeMethod->containingClass(), cpIndex);
                            heuristicTrace(tracer(),
                                "Depth %d: Call at bc index %d is Cold.  Not searching for targets. Signature %s",
                                _recursionDepth, i, tracer()->traceSignature(meth));
                        }
                    }
                    if (unresolvedSymbolsAreCold)
                        flags[i].set(InterpreterEmulator::BytecodePropertyFlag::isCold);
                    _isLeaf = false;
                }
            }

                callExists = true;
                flags[i].set(InterpreterEmulator::BytecodePropertyFlag::isUnsanitizeable);
                break;
            case J9BCinvokespecial:
            case J9BCinvokespecialsplit: {
                if (thisOnStack)
                    hasThisCalls = true;
                cpIndex = bci.next2Bytes();
                resolvedMethod = calltarget->_calleeMethod->getResolvedSpecialMethod(comp(),
                    (bc == J9BCinvokespecialsplit) ? cpIndex |= J9_SPECIAL_SPLIT_TABLE_INDEX_FLAG : cpIndex,
                    &isUnresolvedInCP);
                bool isIndirectCall = false;
                bool isInterface = false;
                TR::Method *interfaceMethod = 0;
                TR::TreeTop *callNodeTreeTop = 0;
                TR::Node *parent = 0;
                TR::Node *callNode = 0;
                TR::ResolvedMethodSymbol *resolvedSymbol = 0;
                TR::Method *meth = comp()->fej9()->createMethod(comp()->trMemory(),
                    calltarget->_calleeMethod->containingClass(), cpIndex);
                const char *sig = meth->signature(comp()->trMemory());
                if (sig && (!strncmp(sig, "jdk/internal/reflect/DirectMethodHandleAccessor.invokeImpl", 58))) {
                    nph.setNeedsPeekingToTrue();
                    heuristicTrace(tracer(),
                        "Depth %d: invokespecial call at bc index %d has Signature %s, enabled peeking for caller to "
                        "propagate prex arg info from caller.",
                        _recursionDepth, i, sig);
                }
                if (!resolvedMethod || isUnresolvedInCP || resolvedMethod->isCold(comp(), false)) {
                    if (tracer()->heuristicLevel()) {
                        if (resolvedMethod) {
                            heuristicTrace(tracer(),
                                "Depth %d: Call at bc index %d is Cold.  Not searching for targets. Signature %s",
                                _recursionDepth, i, tracer()->traceSignature(resolvedMethod));
                        } else {
                            if (bc == J9BCinvokespecialsplit)
                                cpIndex |= J9_SPECIAL_SPLIT_TABLE_INDEX_FLAG;
                            heuristicTrace(tracer(),
                                "Depth %d: Call at bc index %d is Cold.  Not searching for targets. Signature %s",
                                _recursionDepth, i, tracer()->traceSignature(meth));
                        }
                    }
                    if (unresolvedSymbolsAreCold)
                        flags[i].set(InterpreterEmulator::BytecodePropertyFlag::isCold);
                    _isLeaf = false;
                }
            }
                callExists = true;
                flags[i].set(InterpreterEmulator::BytecodePropertyFlag::isUnsanitizeable);
                break;
            case J9BCinvokestatic:
            case J9BCinvokestaticsplit: {
                cpIndex = bci.next2Bytes();
                resolvedMethod = calltarget->_calleeMethod->getResolvedStaticMethod(comp(),
                    (bc == J9BCinvokestaticsplit) ? cpIndex |= J9_STATIC_SPLIT_TABLE_INDEX_FLAG : cpIndex,
                    &isUnresolvedInCP);
                bool isIndirectCall = false;
                bool isInterface = false;
                TR::Method *interfaceMethod = 0;
                TR::TreeTop *callNodeTreeTop = 0;
                TR::Node *parent = 0;
                TR::Node *callNode = 0;
                TR::ResolvedMethodSymbol *resolvedSymbol = 0;

                if (resolvedMethod && resolvedMethod->getRecognizedMethod() == TR::java_util_HashMap_hash) {
                    nph.setNeedsPeekingToTrue();
                    heuristicTrace(tracer(),
                        "Depth %d: invokestatic call at bc index %d has Signature %s, enabled peeking for caller to "
                        "propagate prex arg info from caller.",
                        _recursionDepth, i, tracer()->traceSignature(resolvedMethod));
                }
                if (!resolvedMethod || isUnresolvedInCP || resolvedMethod->isCold(comp(), false)) {
                    if (unresolvedSymbolsAreCold)
                        flags[i].set(InterpreterEmulator::BytecodePropertyFlag::isCold);
                    if (tracer()->heuristicLevel()) {
                        if (resolvedMethod)
                            heuristicTrace(tracer(),
                                "Depth %d: Call at bc index %d is Cold.  Not searching for targets. Signature %s",
                                _recursionDepth, i, tracer()->traceSignature(resolvedMethod));
                        else {
                            if (bc == J9BCinvokestaticsplit)
                                cpIndex |= J9_STATIC_SPLIT_TABLE_INDEX_FLAG;
                            TR::Method *meth = comp()->fej9()->createMethod(comp()->trMemory(),
                                calltarget->_calleeMethod->containingClass(), cpIndex);
                            heuristicTrace(tracer(),
                                "Depth %d: Call at bc index %d is Cold.  Not searching for targets. Signature %s",
                                _recursionDepth, i, tracer()->traceSignature(meth));
                        }
                    }
                }
            }
                callExists = true;
                flags[i].set(InterpreterEmulator::BytecodePropertyFlag::isUnsanitizeable);
                break;
            case J9BCinvokeinterface: {
                cpIndex = bci.next2Bytes();
                TR::Method *meth = comp()->fej9()->createMethod(comp()->trMemory(),
                    calltarget->_calleeMethod->containingClass(), cpIndex);
                if (meth) {
                    const char *sig = meth->signature(comp()->trMemory());
                    if (sig && (!strncmp(sig, "java/util/Map.put", 17) || !strncmp(sig, "java/util/Map.get", 17))) {
                        nph.setNeedsPeekingToTrue();
                        heuristicTrace(tracer(),
                            "Depth %d: invokeinterface call at bc index %d has Signature %s, enabled peeking for "
                            "caller to propagate prex arg info from caller.",
                            _recursionDepth, i, sig);
                    }
#if JAVA_SPEC_VERSION >= 21
                    else if (sig
                        && (!strncmp(sig, "java/lang/foreign/MemorySegment.get", 35)
                            || !strncmp(sig, "java/lang/foreign/MemorySegment.set", 35)
                            || !strncmp(sig, "jdk/internal/reflect/MethodAccessor.invoke", 42)
                            || !strncmp(sig, "jdk/internal/reflect/DirectMethodHandleAccessor.invoke", 54))) {
                        nph.setNeedsPeekingToTrue();
                        heuristicTrace(tracer(),
                            "Depth %d: invokeinterface call at bc index %d has Signature %s, enabled peeking for "
                            "caller to fold layout field load necessary for VarHandle operation inlining.",
                            _recursionDepth, i, sig);
                    }
#endif // JAVA_SPEC_VERSION >= 21
                }
            }
                flags[i].set(InterpreterEmulator::BytecodePropertyFlag::isUnsanitizeable);
                break;
            case J9BCgetfield:
                resolved = calltarget->_calleeMethod->fieldAttributes(comp(), bci.next2Bytes(), &fieldOffset, &type,
                    &isVolatile, 0, &isPrivate, false, &isUnresolvedInCP, false);
                if (!resolved || isUnresolvedInCP) {
                    if (unresolvedSymbolsAreCold)
                        flags[i].set(InterpreterEmulator::BytecodePropertyFlag::isCold);
                    if (!resolved)
                        _isLeaf = false;
                }
                if (isInExceptionRange(calltarget->_calleeMethod, i))
                    flags[i].set(InterpreterEmulator::BytecodePropertyFlag::isUnsanitizeable);
                break;
            case J9BCputfield:
                resolved = calltarget->_calleeMethod->fieldAttributes(comp(), bci.next2Bytes(), &fieldOffset, &type,
                    &isVolatile, 0, &isPrivate, true, &isUnresolvedInCP, false);
                if (!resolved || isUnresolvedInCP) {
                    if (unresolvedSymbolsAreCold)
                        flags[i].set(InterpreterEmulator::BytecodePropertyFlag::isCold);
                    if (!resolved)
                        _isLeaf = false;
                }
                flags[i].set(InterpreterEmulator::BytecodePropertyFlag::isUnsanitizeable);
                break;
            case J9BCgetstatic:
                resolved = calltarget->_calleeMethod->staticAttributes(comp(), bci.next2Bytes(), &staticAddress, &type,
                    &isVolatile, 0, &isPrivate, false, &isUnresolvedInCP, false);
                if (!resolved || isUnresolvedInCP) {
                    if (unresolvedSymbolsAreCold)
                        flags[i].set(InterpreterEmulator::BytecodePropertyFlag::isCold);
                    if (!resolved)
                        _isLeaf = false;
                }
                if (isInExceptionRange(calltarget->_calleeMethod, i))
                    flags[i].set(InterpreterEmulator::BytecodePropertyFlag::isUnsanitizeable);
                break;
            case J9BCputstatic:
                resolved = calltarget->_calleeMethod->staticAttributes(comp(), bci.next2Bytes(), &staticAddress, &type,
                    &isVolatile, 0, &isPrivate, true, &isUnresolvedInCP, false);
                if (!resolved || isUnresolvedInCP) {
                    if (unresolvedSymbolsAreCold)
                        flags[i].set(InterpreterEmulator::BytecodePropertyFlag::isCold);
                    if (!resolved)
                        _isLeaf = false;
                }
                flags[i].set(InterpreterEmulator::BytecodePropertyFlag::isUnsanitizeable);
                break;
            case J9BCaload0:
                if (calltarget->_myCallSite->_isIndirectCall)
                    thisOnStack = true;
                break;
            case J9BCiastore:
            case J9BClastore:
            case J9BCfastore:
            case J9BCdastore:
            case J9BCaastore:
            case J9BCbastore:
            case J9BCcastore:
            case J9BCsastore: // array stores can change the global state - hence unsanitizeable
                flags[i].set(InterpreterEmulator::BytecodePropertyFlag::isUnsanitizeable);
                break;
            case J9BCiaload:
            case J9BClaload:
            case J9BCfaload:
            case J9BCdaload:
            case J9BCaaload:
            case J9BCbaload:
            case J9BCcaload:
            case J9BCsaload:
            case J9BCarraylength: // array accesses are ok as long as we don't catch exception
            case J9BCidiv:
            case J9BCldiv:
            case J9BCfdiv:
            case J9BCddiv:
            case J9BCirem:
            case J9BClrem:
            case J9BCfrem:
            case J9BCdrem:
            case J9BCcheckcast:
            case J9BCinstanceof:
            case J9BCasyncCheck:
                if (isInExceptionRange(calltarget->_calleeMethod, i))
                    flags[i].set(InterpreterEmulator::BytecodePropertyFlag::isUnsanitizeable);
                break;
#if defined(J9VM_OPT_OPENJDK_METHODHANDLE)
            case J9BCinvokedynamic: {
                int32_t callSiteTableEntryIndex = bci.next2Bytes();
                isUnresolvedInCP = false;
                resolvedMethod = calltarget->_calleeMethod->getResolvedDynamicMethod(comp(), callSiteTableEntryIndex,
                    &isUnresolvedInCP);
                if (resolvedMethod && !isUnresolvedInCP) {
                    nph.setNeedsPeekingToTrue();
                    heuristicTrace(tracer(),
                        "Depth %d: Resolved invokedynamic call at bc index %d has Signature %s, enabled peeking for "
                        "caller to propagate prex arg info from caller.",
                        _recursionDepth, i, tracer()->traceSignature(resolvedMethod));
                }
            }
                flags[i].set(InterpreterEmulator::BytecodePropertyFlag::isUnsanitizeable);
                break;
            case J9BCinvokehandle: {
                int32_t methodTypeTableEntryIndex = bci.next2Bytes();
                isUnresolvedInCP = false;
                resolvedMethod = calltarget->_calleeMethod->getResolvedHandleMethod(comp(), methodTypeTableEntryIndex,
                    &isUnresolvedInCP);
                if (resolvedMethod && !isUnresolvedInCP) {
                    nph.setNeedsPeekingToTrue();
                    heuristicTrace(tracer(),
                        "Depth %d: Resolved invokehandle call at bc index %d has Signature %s, enabled peeking for "
                        "caller to propagate prex arg info from caller.",
                        _recursionDepth, i, tracer()->traceSignature(resolvedMethod));
                }
            }
                flags[i].set(InterpreterEmulator::BytecodePropertyFlag::isUnsanitizeable);
                break;
#else
            case J9BCinvokedynamic:
            case J9BCinvokehandle:
#endif // J9VM_OPT_OPENJDK_METHODHANDLE
            case J9BCinvokehandlegeneric:
                // TODO:JSR292: Use getResolvedHandleMethod
            case J9BCmonitorenter:
            case J9BCmonitorexit:
            case J9BCunknown:
                flags[i].set(InterpreterEmulator::BytecodePropertyFlag::isUnsanitizeable);
                break;
            default:
                break;
        }

        if (flags[i].testAny(InterpreterEmulator::BytecodePropertyFlag::isUnsanitizeable))
            debugTrace(tracer(), "BC at index %d is unsanitizeable.", i);
        else if (flags[i].testAny(InterpreterEmulator::BytecodePropertyFlag::isCold))
            debugTrace(tracer(), "BC at index %d is cold.", i);
        else
            debugTrace(tracer(), "BC iteration at index %d.", i); // only print this index if we are debugging

        bcSizes[i] = size;
    }

    auto sizeBeforeAdjustment = size;

    if (adjustEstimateForStringCompression(calltarget->_calleeMethod, size, STRING_COMPRESSION_ADJUSTMENT_FACTOR)) {
        heuristicTrace(tracer(), "*** Depth %d: Adjusting size for %s because of string compression from %d to %d",
            _recursionDepth, callerName, sizeBeforeAdjustment, size);
    }

    if (adjustEstimateForMethodInvoke(calltarget->_calleeMethod, size, METHOD_INVOKE_ADJUSTMENT_FACTOR)) {
        heuristicTrace(tracer(),
            "*** Depth %d: Adjusting size for %s because of java/lang/reflect/Method.invoke from %d to %d",
            _recursionDepth, callerName, sizeBeforeAdjustment, size);
    }

    sizeBeforeAdjustment = size;
    if (adjustEstimateForConstArgs(calltarget, size, CONST_ARG_IN_CALLEE_ADJUSTMENT_FACTOR)) {
        heuristicTrace(tracer(), "*** Depth %d: Adjusting size for %s because of constants in args from %d to %d",
            _recursionDepth, callerName, sizeBeforeAdjustment, size);
    }

    calltarget->_fullSize = size;

    if (calltarget->_calleeSymbol) {
        TR::DebugCounter::incStaticDebugCounter(comp(),
            TR::DebugCounter::debugCounterName(comp(), "inliner/%s/estimatedBytecodeSize/%d",
                calltarget->_calleeSymbol->signature(comp()->trMemory()), calltarget->_fullSize));
    }

    /********* PHASE 2: Generate CFG **********/

    heuristicTrace(tracer(),
        "--- Done Iterating over Bytecodes in call to %s.  size = %d _recursionDepth = %d _analyzedSize = %d _realSize "
        "= %d _sizeThreshold = %d",
        callerName, size, _recursionDepth, _analyzedSize, _realSize, _sizeThreshold);

    if (hasThisCalls && calltarget->_calleeSymbol)
        calltarget->_calleeSymbol->setHasThisCalls(true);

    TR_Array<TR_J9ByteCodeIterator::TryCatchInfo> tryCatchInfo(comp()->trMemory(),
        calltarget->_calleeMethod->numberOfExceptionHandlers(), true, stackAlloc);

    int32_t i;
    for (i = calltarget->_calleeMethod->numberOfExceptionHandlers() - 1; i >= 0; --i) {
        int32_t start, end, type;
        int32_t handler = calltarget->_calleeMethod->exceptionData(i, &start, &end, &type);

        flags[start].set(InterpreterEmulator::BytecodePropertyFlag::bbStart);
        flags[end + 1].set(InterpreterEmulator::BytecodePropertyFlag::bbStart);
        flags[handler].set(InterpreterEmulator::BytecodePropertyFlag::bbStart);

        tryCatchInfo[i].initialize(start, end, handler, (uint32_t)type);
    }

    calltarget->_cfg = new (cfgRegion) TR::CFG(comp(), calltarget->_calleeSymbol, cfgRegion);
    TR::CFG &cfg = *(calltarget->_cfg);
    cfg.setStartAndEnd(TR::Block::createBlock(TR::TreeTop::create(comp(), TR::Node::create(NULL, TR::BBStart, 0)),
                           TR::TreeTop::create(comp(), TR::Node::create(NULL, TR::BBEnd, 0)), cfg),
        TR::Block::createBlock(TR::TreeTop::create(comp(), TR::Node::create(NULL, TR::BBStart, 0)),
            TR::TreeTop::create(comp(), TR::Node::create(NULL, TR::BBEnd, 0)), cfg));

    cfg.getStart()->asBlock()->getEntry()->join(cfg.getStart()->asBlock()->getExit());
    cfg.getEnd()->asBlock()->getEntry()->join(cfg.getEnd()->asBlock()->getExit());
    cfg.getStart()->setNumber(cfg.getNextNodeNumber());
    cfg.allocateNodeNumber();
    cfg.getEnd()->setNumber(cfg.getNextNodeNumber());
    cfg.allocateNodeNumber();

    cfg.getEnd()->asBlock()->setIsEndBlock();

    TR::Block *currentBlock = cfg.getStart()->asBlock();
    currentBlock->setBlockBCIndex(0);

    int32_t endNodeIndex = bci.maxByteCodeIndex() - 1;
    if (endNodeIndex < 0) {
        debugTrace(tracer(), "MaxByteCodeIndex <= 0, setting BC index for end node to 0.");
        endNodeIndex = 0;
    }

    setupNode(cfg.getStart()->asBlock()->getEntry()->getNode(), 0, calltarget->_calleeMethod, comp());
    setupNode(cfg.getStart()->asBlock()->getExit()->getNode(), 0, calltarget->_calleeMethod, comp());
    setupNode(cfg.getEnd()->asBlock()->getEntry()->getNode(), endNodeIndex, calltarget->_calleeMethod, comp());
    setupNode(cfg.getEnd()->asBlock()->getExit()->getNode(), endNodeIndex, calltarget->_calleeMethod, comp());

    debugTrace(tracer(), "PECS: startblock %p %d endblock %p %d", cfg.getStart()->asBlock(),
        cfg.getStart()->getNumber(), cfg.getEnd()->asBlock(), cfg.getEnd()->getNumber());

    bool addFallThruEdge = true;

    debugTrace(tracer(), "PECS: iterating over bc indexes in CFG creation. maxIndex =%d", maxIndex);
    int32_t blockStartSize = 0;
    int32_t startIndex = 0;
    for (TR_J9ByteCode bc = bci.first(); bc != J9BCunknown; bc = bci.next()) {
        int32_t i = bci.bcIndex();
        if (flags[i].testAny(InterpreterEmulator::BytecodePropertyFlag::bbStart)) {
            debugTrace(tracer(), "Calling getBlock.  blocks[%d] = %p", i, blocks[i]);
            TR::Block *newBlock = getBlock(comp(), blocks, calltarget->_calleeMethod, i, cfg);

            if (i != startIndex) {
                currentBlock->setBlockSize(bcSizes[i] - blockStartSize);
                if (cfg.getMethodSymbol())
                    cfg.getMethodSymbol()->addProfilingOffsetInfo(
                        currentBlock->getEntry()->getNode()->getByteCodeIndex(),
                        currentBlock->getEntry()->getNode()->getByteCodeIndex() + currentBlock->getBlockSize());
            }

            if (addFallThruEdge) {
                debugTrace(tracer(), "adding a fallthrough edge between block %p %d and %p %d", currentBlock,
                    currentBlock->getNumber(), newBlock, newBlock->getNumber());
                debugTrace(tracer(), "joining nodes between blocks %p %d and %p %d", currentBlock,
                    currentBlock->getNumber(), newBlock, newBlock->getNumber());
                currentBlock->getExit()->join(newBlock->getEntry());
                cfg.addEdge(currentBlock, newBlock);
            } else {
                addFallThruEdge = true;
            }
            currentBlock = newBlock;

            startIndex = i;
            blockStartSize = bcSizes[i];
        }

        if (flags[i].testAny(InterpreterEmulator::BytecodePropertyFlag::isCold)) {
            partialTrace(tracer(),
                "Setting block %p[%d] blocks[%d]=%p as cold because bytecode %d was identified as cold", currentBlock,
                currentBlock->getNumber(), i, blocks[i], i);
            currentBlock->setIsCold();
            currentBlock->setFrequency(0);
        }
        if (flags[i].testAny(InterpreterEmulator::BytecodePropertyFlag::isUnsanitizeable)) {
            partialTrace(tracer(), "Setting unsanitizeable flag on block %p[%d] blocks[%d]=%p", currentBlock,
                currentBlock->getNumber(), i, blocks[i]);
            currentBlock->setIsUnsanitizeable();
        }

        if (flags[i].testAny(InterpreterEmulator::BytecodePropertyFlag::isBranch)) {
            if (startIndex != i) {
                currentBlock->setBlockSize(bcSizes[i] - blockStartSize);
                if (cfg.getMethodSymbol())
                    cfg.getMethodSymbol()->addProfilingOffsetInfo(
                        currentBlock->getEntry()->getNode()->getByteCodeIndex(),
                        currentBlock->getEntry()->getNode()->getByteCodeIndex() + currentBlock->getBlockSize());
            } else {
                currentBlock->setBlockSize(
                    1); // if there startIndex is the same as the current index then the block consists only of a branch
                if (cfg.getMethodSymbol())
                    cfg.getMethodSymbol()->addProfilingOffsetInfo(
                        currentBlock->getEntry()->getNode()->getByteCodeIndex(),
                        currentBlock->getEntry()->getNode()->getByteCodeIndex() + currentBlock->getBlockSize());
            }

            switch (bc) {
                case J9BCificmpeq:
                case J9BCificmpne:
                case J9BCificmplt:
                case J9BCificmpge:
                case J9BCificmpgt:
                case J9BCificmple:
                case J9BCifacmpeq:
                case J9BCifacmpne:
                case J9BCifeq:
                case J9BCifne:
                case J9BCiflt:
                case J9BCifge:
                case J9BCifgt:
                case J9BCifle:
                case J9BCifnull:
                case J9BCifnonnull: {
                    debugTrace(tracer(), "if branch.i = %d adding edge between blocks %p %d and %p %d", i, currentBlock,
                        currentBlock->getNumber(),
                        getBlock(comp(), blocks, calltarget->_calleeMethod, i + bci.relativeBranch(), cfg),
                        getBlock(comp(), blocks, calltarget->_calleeMethod, i + bci.relativeBranch(), cfg)
                            ->getNumber());

                    setupLastTreeTop(currentBlock, bc, i,
                        getBlock(comp(), blocks, calltarget->_calleeMethod, i + bci.relativeBranch(), cfg),
                        calltarget->_calleeMethod, comp());
                    cfg.addEdge(currentBlock,
                        getBlock(comp(), blocks, calltarget->_calleeMethod, i + bci.relativeBranch(), cfg));
                    addFallThruEdge = true;
                    break;
                }
                case J9BCgoto:
                case J9BCgotow:
                    setupLastTreeTop(currentBlock, bc, i,
                        getBlock(comp(), blocks, calltarget->_calleeMethod, i + bci.relativeBranch(), cfg),
                        calltarget->_calleeMethod, comp());
                    cfg.addEdge(currentBlock,
                        getBlock(comp(), blocks, calltarget->_calleeMethod, i + bci.relativeBranch(), cfg));
                    addFallThruEdge = false;
                    break;
                case J9BCReturnC:
                case J9BCReturnS:
                case J9BCReturnB:
                case J9BCReturnZ:
                case J9BCgenericReturn:
                case J9BCathrow:
                    setupLastTreeTop(currentBlock, bc, i, cfg.getEnd()->asBlock(), calltarget->_calleeMethod, comp());
                    cfg.addEdge(currentBlock, cfg.getEnd());
                    addFallThruEdge = false;
                    break;
                case J9BCtableswitch: {
                    int32_t index = bci.defaultTargetIndex();
                    TR::Block *defaultBlock
                        = getBlock(comp(), blocks, calltarget->_calleeMethod, i + bci.nextSwitchValue(index), cfg);
                    setupLastTreeTop(currentBlock, bc, i, defaultBlock, calltarget->_calleeMethod, comp());
                    cfg.addEdge(currentBlock, defaultBlock);
                    int32_t low = bci.nextSwitchValue(index);
                    int32_t high = bci.nextSwitchValue(index) - low + 1;
                    for (int32_t j = 0; j < high; ++j)
                        cfg.addEdge(currentBlock,
                            getBlock(comp(), blocks, calltarget->_calleeMethod, i + bci.nextSwitchValue(index), cfg));
                    addFallThruEdge = false;
                    break;
                }
                case J9BClookupswitch: {
                    int32_t index = bci.defaultTargetIndex();
                    TR::Block *defaultBlock
                        = getBlock(comp(), blocks, calltarget->_calleeMethod, i + bci.nextSwitchValue(index), cfg);
                    setupLastTreeTop(currentBlock, bc, i, defaultBlock, calltarget->_calleeMethod, comp());
                    cfg.addEdge(currentBlock, defaultBlock);
                    int32_t tableSize = bci.nextSwitchValue(index);
                    for (int32_t j = 0; j < tableSize; ++j) {
                        index += 4; // match value
                        cfg.addEdge(currentBlock,
                            getBlock(comp(), blocks, calltarget->_calleeMethod, i + bci.nextSwitchValue(index), cfg));
                    }
                    addFallThruEdge = false;
                    break;
                }
                default:
                    break;
            }
        }
    }

    for (i = 0; i < (int32_t)tryCatchInfo.size(); ++i) {
        TR_J9ByteCodeIterator::TryCatchInfo *handlerInfo = &tryCatchInfo[i];

        blocks[handlerInfo->_handlerIndex]->setHandlerInfoWithOutBCInfo(handlerInfo->_catchType, 0,
            handlerInfo->_handlerIndex, calltarget->_calleeMethod, comp());

        for (int32_t j = handlerInfo->_startIndex; j <= handlerInfo->_endIndex; ++j)
            if (blocks[j])
                cfg.addExceptionEdge(blocks[j], blocks[handlerInfo->_handlerIndex]);
    }

    return cfg;
}

bool TR_J9EstimateCodeSize::realEstimateCodeSize(TR_CallTarget *calltarget, TR_CallStack *prevCallStack,
    bool recurseDown, TR::Region &cfgRegion, int32_t callerAnalyzedSizeThreshold)
{
    TR_ASSERT(calltarget->_calleeMethod, "assertion failure");

    heuristicTrace(tracer(), "*** Depth %d: ECS CSI -- calltarget = %p , _ecsPrexArgInfo = %p", _recursionDepth,
        calltarget, calltarget->_ecsPrexArgInfo);

    if (tracer()->heuristicLevel() && calltarget->_ecsPrexArgInfo) {
        heuristicTrace(tracer(), "ECS CSI -- ArgInfo :");
        calltarget->_ecsPrexArgInfo->dumpTrace();
    }

    TR_InlinerDelimiter delimiter(tracer(), "realEstimateCodeSize");

    if (calltarget->_calleeMethod->numberOfExceptionHandlers() > 0)
        _hasExceptionHandlers = true;

    // TR::Compilation * comp = _inliner->comp();

    char nameBuffer[1024];
    const char *callerName = NULL;
    if (tracer()->heuristicLevel())
        callerName = comp()->fej9()->sampleSignature(calltarget->_calleeMethod->getPersistentIdentifier(), nameBuffer,
            1024, comp()->trMemory());

    heuristicTrace(tracer(),
        "*** Depth %d: ECS to begin for target %p signature %s size assuming we can partially inline (analyzed size)  "
        "= %d total real size so far = %d sizeThreshold %d",
        _recursionDepth, calltarget, callerName, _analyzedSize, _realSize, _sizeThreshold);

    TR_ByteCodeInfo newBCInfo;
    newBCInfo.setDoNotProfile(0);
    TR::ResolvedMethodSymbol *methodSymbol
        = TR::ResolvedMethodSymbol::create(comp()->trHeapMemory(), calltarget->_calleeMethod, comp());
    if (_mayHaveVirtualCallProfileInfo) {
        if (!comp()->incInlineDepth(methodSymbol, calltarget->_myCallSite->_bcInfo, 0, NULL,
                !calltarget->_myCallSite->_isIndirectCall)) {
            return false; // this is intentional
                          // calling returnCleanup here will result in assertion
                          // as incInlineDepth doesn't do anything
        }

        newBCInfo.setCallerIndex(comp()->getCurrentInlinedSiteIndex());
    }

    if (comp()->getVisitCount() > HIGH_VISIT_COUNT) {
        heuristicTrace(tracer(), "Depth %d: estimateCodeSize aborting due to high comp()->getVisitCount() of %d",
            _recursionDepth, comp()->getVisitCount());
        return returnCleanup(ECS_VISITED_COUNT_THRESHOLD_EXCEEDED);
    }

    static const char *mrd = feGetEnv("TR_MaxRecursionDepth");
    static const int32_t maxRecDepth = mrd ? atoi(mrd) : MAX_ECS_RECURSION_DEPTH;

    if (_recursionDepth > maxRecDepth) {
        calltarget->_isPartialInliningCandidate = false;
        heuristicTrace(tracer(), "*** Depth %d: ECS end for target %p signature %s. Exceeded Recursion Depth",
            _recursionDepth, calltarget, callerName);
        return returnCleanup(ECS_RECURSION_DEPTH_THRESHOLD_EXCEEDED);
    }

    InterpreterEmulator bci(calltarget, methodSymbol, static_cast<TR_J9VMBase *>(comp()->fej9()), comp(), tracer(),
        this);

    int32_t maxIndex = bci.maxByteCodeIndex() + 5;

    flags8_t *flags = (flags8_t *)comp()->trMemory()->allocateStackMemory(maxIndex * sizeof(flags8_t));
    memset(flags, 0, maxIndex * sizeof(flags8_t));

    TR_CallSite **callSites = (TR_CallSite **)comp()->trMemory()->allocateStackMemory(maxIndex * sizeof(TR_CallSite *));
    memset(callSites, 0, maxIndex * sizeof(TR_CallSite *));

    bool unresolvedSymbolsAreCold = comp()->notYetRunMeansCold();

    TR_CallStack callStack(comp(), 0, calltarget->_calleeMethod, prevCallStack, 0);

    TR_PrexArgInfo *argsFromSymbol = TR_PrexArgInfo::buildPrexArgInfoForMethodSymbol(methodSymbol, tracer());

    if (!TR_PrexArgInfo::validateAndPropagateArgsFromCalleeSymbol(argsFromSymbol, calltarget->_ecsPrexArgInfo,
            tracer())) {
        heuristicTrace(tracer(), "*** Depth %d: ECS end for target %p signature %s. Incompatible arguments",
            _recursionDepth, calltarget, callerName);
        return returnCleanup(ECS_ARGUMENTS_INCOMPATIBLE);
    }

    NeedsPeekingHeuristic nph(calltarget, bci, methodSymbol, comp());
    // this might be a little bit too verbose, so let's hide the heuristic's output behind this env var
    static char *traceNeedsPeeking = feGetEnv("TR_traceNeedsPeekingHeuristic");
    if (traceNeedsPeeking) {
        nph.setTracer(tracer());
    }

    bool wasPeekingSuccessful = false;

    const static bool debugMHInlineWithOutPeeking = feGetEnv("TR_DebugMHInlineWithOutPeeking") ? true : false;
    bool mhInlineWithPeeking = comp()->getOption(TR_DisableMHInlineWithoutPeeking);
    const static bool disableMethodHandleInliningAfterFirstPass
        = feGetEnv("TR_DisableMethodHandleInliningAfterFirstPass") ? true : false;
    bool isArchetypeSpecimen = calltarget->_calleeMethod->convertToMethod()->isArchetypeSpecimen();
    bool inlineArchetypeSpecimen
        = isArchetypeSpecimen && (!disableMethodHandleInliningAfterFirstPass || _inliner->firstPass());
    bool inlineLambdaFormGeneratedMethod = comp()->fej9()->isLambdaFormGeneratedMethod(calltarget->_calleeMethod)
        && (!disableMethodHandleInliningAfterFirstPass || _inliner->firstPass());

    TR::Block **blocks = (TR::Block **)comp()->trMemory()->allocateStackMemory(maxIndex * sizeof(TR::Block *));
    memset(blocks, 0, maxIndex * sizeof(TR::Block *));

    TR::CFG &cfg = processBytecodeAndGenerateCFG(calltarget, cfgRegion, bci, nph, blocks, flags);

    // No need to peek LF methods, as we'll always interpret the method with state in order to propagate object info
    // through bytecodes to find call targets.
    if (!inlineLambdaFormGeneratedMethod
        && ((nph.doPeeking() && !isArchetypeSpecimen && recurseDown)
            || (inlineArchetypeSpecimen && mhInlineWithPeeking))) {
        heuristicTrace(tracer(), "*** Depth %d: ECS CSI -- needsPeeking is true for calltarget %p", _recursionDepth,
            calltarget);

        bool ilgenSuccess = (NULL
            != methodSymbol->getResolvedMethod()->genMethodILForPeekingEvenUnderMethodRedefinition(methodSymbol, comp(),
                false, calltarget->_ecsPrexArgInfo));
        if (ilgenSuccess) {
            heuristicTrace(tracer(), "*** Depth %d: ECS CSI -- peeking was successfull for calltarget %p",
                _recursionDepth, calltarget);
            _inliner->getUtil()->clearArgInfoForNonInvariantArguments(calltarget->_ecsPrexArgInfo, methodSymbol,
                tracer());
            wasPeekingSuccessful = true;
        }
    } else if (inlineArchetypeSpecimen && !mhInlineWithPeeking && debugMHInlineWithOutPeeking) {
        debugTrace(tracer(),
            "printing out trees and bytecodes through peeking because DebugMHInlineWithOutPeeking is on\n");
        methodSymbol->getResolvedMethod()->genMethodILForPeekingEvenUnderMethodRedefinition(methodSymbol, comp(), false,
            NULL);
    }

    int size = calltarget->_fullSize;

    // Adjust call frequency for unknown or direct calls, for which we don't get profiling information
    //
    TR_ValueProfileInfoManager *profileManager = TR_ValueProfileInfoManager::get(comp());
    bool callGraphEnabled
        = !comp()->getOption(TR_DisableCallGraphInlining); // profileManager->isCallGraphProfilingEnabled(comp());
    if (!_inliner->firstPass() || inlineArchetypeSpecimen || inlineLambdaFormGeneratedMethod)
        callGraphEnabled = false; // TODO: Work out why this doesn't function properly on subsequent passes
    if (callGraphEnabled && recurseDown) {
        TR_OpaqueMethodBlock *method = calltarget->_myCallSite->_callerResolvedMethod->getPersistentIdentifier();
        uint32_t bcIndex = calltarget->_myCallSite->_bcInfo.getByteCodeIndex();

        if (_lastCallBlockFrequency > 0)
            cfg._calledFrequency = _lastCallBlockFrequency;
    } else if (callGraphEnabled) {
        cfg._calledFrequency = 10000;
    }

    cfg.propagateColdInfo(callGraphEnabled); // propagate coldness but also generate frequency information
    // for blocks if call graph profiling is enabled

    if (tracer()->heuristicLevel()) {
        heuristicTrace(tracer(), "After propagating the coldness info\n");
        heuristicTrace(tracer(), "<cfg>");
        for (TR::CFGNode *node = cfg.getFirstNode(); node; node = node->getNext()) {
            comp()->findOrCreateDebug()->print(comp()->log(), node, 6);
        }
        heuristicTrace(tracer(), "</cfg>");
    }

    bool callsitesAreCreatedFromTrees = false;
    if (wasPeekingSuccessful && comp()->getOrCreateKnownObjectTable()
        && calltarget->_calleeMethod->convertToMethod()->isArchetypeSpecimen()) {
        TR::Block *currentInlinedBlock = NULL;
        // call sites in method handle thunks are created from trees so skip bci.findAndCreateCallsitesFromBytecodes
        // below
        callsitesAreCreatedFromTrees = true;
        TR::NodeChecklist visited(comp());
        for (TR::TreeTop *tt = methodSymbol->getFirstTreeTop(); tt; tt = tt->getNextTreeTop()) {
            if (tt->getNode()->getOpCodeValue() == TR::BBStart)
                /*
                 * TODO: we should use the proper block with correct block frequency info
                 * but profiling for method handle thunks doesn't work yet
                 */
                currentInlinedBlock = tt->getEnclosingBlock();

            if (tt->getNode()->getNumChildren() > 0 && tt->getNode()->getFirstChild()->getOpCode().isCall()) {
                TR::Node *parent = tt->getNode();
                TR::Node *callNode = tt->getNode()->getFirstChild();
                TR::SymbolReference *symRef = callNode->getSymbolReference();
                if (!callNode->getSymbolReference()->isUnresolved() && !visited.contains(callNode)
                    && !callSites[callNode->getByteCodeIndex()]) // skip if the callsite has already been created for
                                                                 // this byte code index
                {
                    int i = callNode->getByteCodeIndex();
                    visited.add(callNode);
                    TR_ResolvedMethod *resolvedMethod
                        = callNode->getSymbol()->getResolvedMethodSymbol()->getResolvedMethod();
                    TR::RecognizedMethod rm = resolvedMethod->getRecognizedMethod();

                    TR_CallSite *callsite = TR_CallSite::create(tt, parent, callNode, resolvedMethod->classOfMethod(),
                        symRef, resolvedMethod, comp(), comp()->trMemory(), heapAlloc, calltarget->_calleeMethod,
                        _recursionDepth, false);

                    TR_PrexArgInfo *argInfo = calltarget->_ecsPrexArgInfo;

                    callsite->_callerBlock = currentInlinedBlock;
                    if (isInlineable(&callStack, callsite)) {
                        callSites[i] = callsite;
                        bci._inlineableCallExists = true;

                        if (!currentInlinedBlock->isCold())
                            _hasNonColdCalls = true;
                        for (int j = 0; j < callSites[i]->numTargets(); j++)
                            callSites[i]->getTarget(j)->_originatingBlock = currentInlinedBlock;
                    } else {
                        // support counters
                        calltarget->addDeadCallee(callsite);
                    }

                    // clearing the node generated by peeking ilgen
                    // _callNode will be filled with node generated by actual ilgen @see
                    // TR_InlinerBase::findAndUpdateCallSiteInGraph
                    callsite->_callNode = NULL;
                }
            }
        }
    }

    if (!callsitesAreCreatedFromTrees) {
        bci.prepareToFindAndCreateCallsites(blocks, flags, callSites, &cfg, &newBCInfo, _recursionDepth, &callStack);
        bool iteratorWithState = (inlineArchetypeSpecimen && !mhInlineWithPeeking) || inlineLambdaFormGeneratedMethod;

// in JDK21+, iterating bytecodes of MemorySegment methods with state is necesssary to obtain the segment view
// VarHandle object through folding ValueLayouts$AbstractValueLayout.accessHandle() if the VarHandle has been created
#if JAVA_SPEC_VERSION >= 21
        {
            TR::RecognizedMethod rm = calltarget->_calleeMethod->getRecognizedMethod();
            // The fine-grained get_X/set_X recognizers required for direct
            // lowering transformations are a subset of java_lang_foreign_MemorySegment_method
            // and need the same stateful iteration
            switch (rm) {
                case TR::java_lang_foreign_MemorySegment_method:
                case TR::java_lang_foreign_MemorySegment_get_OfBoolean:
                case TR::java_lang_foreign_MemorySegment_get_OfByte:
                case TR::java_lang_foreign_MemorySegment_get_OfChar:
                case TR::java_lang_foreign_MemorySegment_get_OfShort:
                case TR::java_lang_foreign_MemorySegment_get_OfInt:
                case TR::java_lang_foreign_MemorySegment_get_OfLong:
                case TR::java_lang_foreign_MemorySegment_get_OfFloat:
                case TR::java_lang_foreign_MemorySegment_get_OfDouble:
                case TR::java_lang_foreign_MemorySegment_set_OfBoolean:
                case TR::java_lang_foreign_MemorySegment_set_OfByte:
                case TR::java_lang_foreign_MemorySegment_set_OfChar:
                case TR::java_lang_foreign_MemorySegment_set_OfShort:
                case TR::java_lang_foreign_MemorySegment_set_OfInt:
                case TR::java_lang_foreign_MemorySegment_set_OfLong:
                case TR::java_lang_foreign_MemorySegment_set_OfFloat:
                case TR::java_lang_foreign_MemorySegment_set_OfDouble:
                    heuristicTrace(tracer(),
                        "Callee method is a MemorySegment method. Setting iteratorWithState to true.\n");
                    iteratorWithState = true;
                    break;
                default:
                    break;
            }
        }
#endif // JAVA_SPEC_VERSION >= 21

        if (!bci.findAndCreateCallsitesFromBytecodes(wasPeekingSuccessful, iteratorWithState)) {
            heuristicTrace(tracer(),
                "*** Depth %d: ECS end for target %p signature %s. bci.findAndCreateCallsitesFromBytecode failed",
                _recursionDepth, calltarget, callerName);
            return returnCleanup(ECS_CALLSITES_CREATION_FAILED);
        }
        _hasNonColdCalls = bci._nonColdCallExists;
    }

    if (comp()->isServerInlining()) {
        int coldCode = 0;
        int executedCode = 0;
        bool isCold = false;
        int coldBorderFrequency = 20;

        for (TR_J9ByteCode bc = bci.first(); bc != J9BCunknown; bc = bci.next()) {
            int32_t i = bci.bcIndex();
            if (blocks[i]) {
                if (!blocks[i]->isCold() && blocks[i]->getFrequency() > coldBorderFrequency)
                    isCold = false;
                else
                    isCold = true;
            }

            if (isCold)
                coldCode++;
            else
                executedCode++;
        }

        if (executedCode != 0) {
            float ratio = ((float)executedCode) / ((float)(coldCode + executedCode));

            if (recurseDown) {
                if (ratio < 0.7f) {
                    ratio = 0.7f;
                }
            } else {
                if (ratio < 0.1f) {
                    ratio = 0.1f;
                }
            }

            calltarget->_fullSize = (int)((float)calltarget->_fullSize * ratio);
            heuristicTrace(tracer(), "Depth %d: Opt Server is reducing size of call to %d", _recursionDepth,
                calltarget->_fullSize);
        }
    } else if (_inliner->getPolicy()->aggressiveSmallAppOpts()) {
        TR_J9InlinerPolicy *j9inlinerPolicy = (TR_J9InlinerPolicy *)_inliner->getPolicy();
        if (j9inlinerPolicy->aggressivelyInlineInLoops() && calltarget && calltarget->_calleeMethod
            && strncmp(calltarget->_calleeMethod->classNameChars(), "java/math/BigDecimal",
                   calltarget->_calleeMethod->classNameLength())
                != 0) {
            if ((callStack._inALoop) && (calltarget->_fullSize > 10)) {
                calltarget->_fullSize = 10;
                heuristicTrace(tracer(), "Opt Server is reducing size of call to %d", calltarget->_fullSize);
            }
        } else
            heuristicTrace(tracer(),
                "Omitting Big Decimal method from size readjustment, calltarget = %p calleemethod = %p", calltarget,
                calltarget ? calltarget->_calleeMethod : 0);
    }

    if (_inliner->forceInline(calltarget)) {
        calltarget->_fullSize = 0;
        calltarget->_partialSize = 0;
    }

    /*************** PHASE 3:  Optimistically Assume we can partially inline calltarget and add to an analyzedSize
     * ******************/

    TR_Queue<TR::Block> callBlocks(comp()->trMemory());
    bool isCandidate = trimBlocksForPartialInlining(calltarget, &callBlocks);

    switch (calltarget->_calleeMethod->getRecognizedMethod()) {
        case TR::java_util_HashMap_get:
        case TR::java_util_HashMap_findNonNullKeyEntry:
            calltarget->_isPartialInliningCandidate = false;
            isCandidate = false;
            break;
        default:
            break;
    }

    int32_t initialAnalyzedSize = _analyzedSize;
    int32_t initialRealSize = _realSize;

    if (isCandidate)
        _analyzedSize += calltarget->_partialSize;
    else
        _analyzedSize += calltarget->_fullSize;

    int32_t sizeThreshold = _sizeThreshold;
    if (isCandidate)
        sizeThreshold = std::max(4096, sizeThreshold);
    /// if(_analyzedSize > _sizeThreshold)   // even optimistically we've blown our budget
    heuristicTrace(tracer(),
        "--- Depth %d: Checking Analyzed size vs Size Threshold: _analyzedSize %d _sizeThreshold %d sizeThreshold %d ",
        _recursionDepth, _analyzedSize, _sizeThreshold, sizeThreshold);

    static const char *af = feGetEnv("TR_AnalyzedAllowanceFactor");
    static const int32_t allowanceFactor = af ? atoi(af) : DEFAULT_ANALYZED_ALLOWANCE_FACTOR;

    int32_t analyzedSizeThreshold = allowanceFactor * sizeThreshold;

    bool callTargetIsForceInline = false;

    // At veryHot and scorching compilations, use a higher analyzed size threshold for methods that are
    // always worth inlining along with their sub call graphs. This ensures that we do not prematurely
    // terminate ECS along call graphs that should be inlined. At lower opt-levels, due to the the smaller
    // inlining budget available, benefitting from analyzing such call graphs with a larger size threshold
    // is rare. Therefore, contributing signficiantly to the overall compilation overhead with enabling
    // this at warm and hot opt-levels is not justifiable based on current observations in various workloads.
    if (comp()->getMethodHotness() == veryHot || comp()->getMethodHotness() == scorching) {
        if (callerAnalyzedSizeThreshold > analyzedSizeThreshold) {
            analyzedSizeThreshold = callerAnalyzedSizeThreshold;
        } else if (_inliner->alwaysWorthInlining(calltarget->_calleeMethod, NULL)) {
            static int32_t forceInlineMultiplier = DEFAULT_FORCEINLINE_MULTIPLIER;
            static const char *forceInlineMultiplierStr = feGetEnv("TR_ForceInlineMultiplier");
            if (forceInlineMultiplierStr)
                forceInlineMultiplier = atoi(forceInlineMultiplierStr);

            analyzedSizeThreshold *= forceInlineMultiplier;
            callTargetIsForceInline = true;
        }
    }

    if (_analyzedSize > analyzedSizeThreshold) // even optimistically we've blown our budget
    {
        calltarget->_isPartialInliningCandidate = false;
        heuristicTrace(tracer(),
            "*** Depth %d: ECS end for target %p signature %s. analyzedSize exceeds analyzedSize threshold %d",
            _recursionDepth, calltarget, callerName, analyzedSizeThreshold);
        return returnCleanup(ECS_OPTIMISTIC_SIZE_THRESHOLD_EXCEEDED);
    }

    if (!recurseDown) {
        heuristicTrace(tracer(),
            "*** Depth %d: ECS end for target %p signature %s. recurseDown set to false. size = %d _fullSize = %d",
            _recursionDepth, calltarget, callerName, size, calltarget->_fullSize);
        return returnCleanup(ECS_NORMAL);
    }

    /****************** Phase 4: Deal with Inlineable Calls **************************/
    TR::Block *currentBlock = NULL;
    for (TR_J9ByteCode bc = bci.first(); bc != J9BCunknown && bci._inlineableCallExists; bc = bci.next()) {
        int32_t i = bci.bcIndex();
        // heuristicTrace(tracer(),"--- Depth %d: Checking _real size vs Size Threshold: _realSize %d _sizeThreshold %d
        // sizeThreshold %d ",_recursionDepth, _realSize, _sizeThreshold, sizeThreshold);

        if ((!callTargetIsForceInline && _realSize > sizeThreshold)
            || (callTargetIsForceInline && _realSize > analyzedSizeThreshold)) {
            heuristicTrace(tracer(),
                "*** Depth %d: ECS end for target %p signature %s. real size %d exceeds sizeThreshold %d",
                _recursionDepth, calltarget, callerName, _realSize, sizeThreshold);
            return returnCleanup(ECS_REAL_SIZE_THRESHOLD_EXCEEDED);
        }

        if (blocks[i])
            currentBlock = blocks[i];

        newBCInfo.setByteCodeIndex(i);
        if (callSites[i]) {
            callSites[i]->setDepth(_recursionDepth);
            debugTrace(tracer(), "Found a call at bytecode %d, depth = %d", i, _recursionDepth);

            // TODO: Investigate if we should add BigAppOpts opts here
            for (int32_t j = 0; j < callSites[i]->numTargets(); j++) {
                TR_CallTarget *targetCallee = callSites[i]->getTarget(j);

                char nameBuffer[1024];
                const char *calleeName = NULL;
                if (tracer()->heuristicLevel())
                    calleeName = comp()->fej9()->sampleSignature(targetCallee->_calleeMethod->getPersistentIdentifier(),
                        nameBuffer, 1024, comp()->trMemory());

                if (callGraphEnabled && !currentBlock->isCold()) {
                    // TODO: This coldCallInfoIsReliable logic should be in a more
                    // central place so everyone agrees on it.  It shouldn't just be
                    // for inliner.
                    //
                    bool coldCallInfoIsReliable = !cameFromArchetypeSpecimen(calltarget->_calleeMethod);

                    if (_inliner->getPolicy()->tryToInline(targetCallee, &callStack, true)) {
                        heuristicTrace(tracer(), "tryToInline filter matched %s",
                            targetCallee->_calleeMethod->signature(comp()->trMemory()));
                    } else {
                        // Now check the invocation count for the callee if interpreted.
                        bool isInterpretedCallWithLowFrequency = false;
                        static bool shouldNotInlineInterpretedMethods
                            = feGetEnv("TR_DisableSkippingInliningOfColdInterpretedMethods") == NULL;
                        if (shouldNotInlineInterpretedMethods) {
                            static bool includeWarmCompilationsAsWell
                                = feGetEnv("TR_EnableSkippingInliningOfColdInterpretedMethodsInWarm") != NULL;
                            if (targetCallee->_calleeMethod->isInterpretedForHeuristics()
                                && !comp()->fej9()->compiledAsDLTBefore(targetCallee->_calleeMethod)) {
                                if (comp()->getMethodHotness() > warm) {
                                    static const char *cutOffHotAndAbove
                                        = feGetEnv("TR_FreqCutOffForInterpretedCalleeInHotAndAbove");
                                    static const int32_t cutOffFreqForHotAndAbove = cutOffHotAndAbove
                                        ? atoi(cutOffHotAndAbove)
                                        : FREQ_CUTOFF_INTERPRETED_HOTANDABOVE;
                                    isInterpretedCallWithLowFrequency
                                        = currentBlock->getFrequency() < cutOffFreqForHotAndAbove;
                                } else if (includeWarmCompilationsAsWell && comp()->getMethodHotness() == warm) {
                                    static const char *cutOffForWarm
                                        = feGetEnv("TR_FreqCutOffForInterpretedCalleeInWarm");
                                    static const int32_t cutOffFreqForWarm
                                        = cutOffForWarm ? atoi(cutOffForWarm) : FREQ_CUTOFF_INTERPRETED_WARM;
                                    isInterpretedCallWithLowFrequency
                                        = currentBlock->getFrequency() < cutOffFreqForWarm;
                                }
                                heuristicTrace(tracer(),
                                    "Depth %d: callee %s is interpreted and isInterpretedCallWithLowFrequency = %s.",
                                    _recursionDepth, calleeName, isInterpretedCallWithLowFrequency ? "true" : "false");
                            }
                        }

                        static const char *fc = feGetEnv("TR_FrequencyCutoff");
                        static const int32_t freqCutoff = fc ? atoi(fc) : DEFAULT_FREQ_CUTOFF;

                        bool isColdCall
                            = (currentBlock->getFrequency() < freqCutoff || isInterpretedCallWithLowFrequency)
                            && !(_inliner->alwaysWorthInlining(targetCallee->_calleeMethod, NULL));

                        if (coldCallInfoIsReliable && isColdCall) {
                            heuristicTrace(tracer(),
                                "Depth %d: Skipping estimate on call %s, with block frequency %d, because it's cold.",
                                _recursionDepth, calleeName, currentBlock->getFrequency());
                            callSites[i]->removecalltarget(j, tracer(), Cold_Call);
                            j--;
                            continue;
                        }

                        if (comp()->getMethodHotness() <= warm && comp()->isServerInlining()
                            && calltarget->_calleeMethod->isWarmCallGraphTooBig(i, comp())
                            && !_inliner->alwaysWorthInlining(targetCallee->_calleeMethod, NULL)) {
                            heuristicTrace(tracer(),
                                "Depth %d: Skipping estimate on call %s because its warm call graph is too big.",
                                _recursionDepth, calleeName);
                            callSites[i]->removecalltarget(j, tracer(), Cold_Call);
                            j--;
                            continue;
                        }
                    }
                }

                // inline Native method even if it is cold as the Natives
                // are usually very small and inlining them would not hurt
                if (currentBlock->isCold()
                    && !_inliner->alwaysWorthInlining(targetCallee->_calleeMethod, callSites[i]->_callNode)) {
                    heuristicTrace(tracer(), "Depth %d: Skipping estimate on call %s, because it's in a cold block.",
                        _recursionDepth, calleeName);
                    callSites[i]->removecalltarget(j, tracer(), Cold_Block);
                    j--;
                    continue;
                }

                if (_analyzedSize <= analyzedSizeThreshold) // for multiple calltargets, is this the desired behaviour?
                {
                    _recursionDepth++;
                    _numOfEstimatedCalls++;

                    _lastCallBlockFrequency = currentBlock->getFrequency();

                    debugTrace(tracer(),
                        "About to call ecs on call target %p at depth %d _analyzedSize = %d _realSize = %d "
                        "_sizeThreshold = %d",
                        targetCallee, _recursionDepth, _analyzedSize, _realSize, _sizeThreshold);
                    heuristicTrace(tracer(),
                        "--- Depth %d: EstimateCodeSize to recursively estimate call from %s to %s", _recursionDepth,
                        callerName, calleeName);

                    int32_t origAnalyzedSize = _analyzedSize;
                    int32_t origRealSize = _realSize;
                    int32_t origBigCalleesSize = _bigCalleesSize;
                    bool prevNonColdCalls = _hasNonColdCalls;
                    bool estimateSuccess
                        = estimateCodeSize(targetCallee, &callStack, /* recurseDown */ true, analyzedSizeThreshold);
                    bool calltargetSetTooBig = false;
                    bool calleeHasNonColdCalls = _hasNonColdCalls;
                    _hasNonColdCalls = prevNonColdCalls; // reset the bool for the parent

                    // update analyzedSize and cull candidates

                    if ((comp()->getMethodHotness() >= warm) && comp()->isServerInlining()) {
                        int32_t bigCalleeThreshold;
                        int32_t freqCutoff = comp()->getMethodHotness() <= warm
                            ? comp()->getOptions()->getBigCalleeFrequencyCutoffAtWarm()
                            : comp()->getOptions()->getBigCalleeFrequencyCutoffAtHot();
                        bool isColdCall = (currentBlock->getFrequency() <= freqCutoff)
                            && !_inliner->alwaysWorthInlining(targetCallee->_calleeMethod, NULL);

                        if (comp()->getMethodHotness() <= warm) {
                            bigCalleeThreshold = isColdCall
                                ? comp()->getOptions()->getBigCalleeThresholdForColdCallsAtWarm()
                                : comp()->getOptions()->getBigCalleeThreshold();
                        } else // above warm
                        {
                            if (isColdCall) {
                                bigCalleeThreshold = comp()->getOptions()->getBigCalleeThresholdForColdCallsAtHot();
                            } else {
                                if (comp()->getMethodHotness() == scorching
                                    || (comp()->getMethodHotness() == veryHot && comp()->isProfilingCompilation())) {
                                    bigCalleeThreshold = comp()->getOptions()->getBigCalleeScorchingOptThreshold();
                                } else {
                                    bigCalleeThreshold = comp()->getOptions()->getBigCalleeHotOptThreshold();
                                }
                            }
                        }

                        int32_t bigCalleesSizeBelowMe = _bigCalleesSize - origBigCalleesSize;
                        if ((_analyzedSize - origAnalyzedSize - bigCalleesSizeBelowMe) > bigCalleeThreshold) {
                            calltarget->_calleeMethod->setWarmCallGraphTooBig(newBCInfo.getByteCodeIndex(), comp());
                            _bigCalleesSize
                                = _bigCalleesSize + _analyzedSize - origAnalyzedSize - bigCalleesSizeBelowMe;
                            heuristicTrace(tracer(), "set warmcallgraphtoobig for method %s at index %d\n", calleeName,
                                newBCInfo.getByteCodeIndex());
                            //_analyzedSize = origAnalyzedSize;
                            //_realSize = origRealSize;
                            calltargetSetTooBig = true;
                        }
                    }

                    if (!estimateSuccess && !calltargetSetTooBig) {
                        int32_t estimatedSize = (_analyzedSize - origAnalyzedSize);
                        int32_t bytecodeSize = targetCallee->_calleeMethod->maxBytecodeIndex();
                        bool inlineAnyway = false;

                        static const char *git = feGetEnv("TR_GraceInliningThreshold");
                        static const int32_t graceInliningThreshold
                            = git ? atoi(git) : DEFAULT_GRACE_INLINING_THRESHOLD;

                        if (estimatedSize < graceInliningThreshold)
                            inlineAnyway = true;

                        // non cold calls are checked here probably since we did not add any call sites from the callee
                        // that failed estimation, and so we are making sure that we did not miss out on anything
                        // important (non cold)
                        //
                        if (inlineAnyway && !calleeHasNonColdCalls) {
                            // This resetting is probably needed on this path since we are inlining despite exceeding
                            // some condition/threshold and so it would be an odd state to carry on with _analyzedSize
                            // being potentially more than sizeThreshold
                            //
                            _analyzedSize = origAnalyzedSize;
                            _realSize = origRealSize;
                        } else if (!_inliner->alwaysWorthInlining(targetCallee->_calleeMethod, NULL)) {
                            calltarget->_isPartialInliningCandidate = false;
                            callSites[i]->removecalltarget(j, tracer(), Callee_Too_Many_Bytecodes);
                            //_analyzedSize = origAnalyzedSize;
                            _realSize = origRealSize;
                            calltarget->addDeadCallee(callSites[i]);
                            j--;
                            _numOfEstimatedCalls--;
                            heuristicTrace(tracer(),
                                "Depth %d: estimateCodeSize skipping estimated call and resetting _realSize to %d",
                                _recursionDepth, _realSize);
                        }

                        if (comp()->getVisitCount() > HIGH_VISIT_COUNT) {
                            heuristicTrace(tracer(),
                                "Depth %d: estimateCodeSize aborting due to high comp()->getVisitCount() of %d",
                                _recursionDepth, comp()->getVisitCount());
                            return returnCleanup(ECS_VISITED_COUNT_THRESHOLD_EXCEEDED);
                        }
                    } else if (calltargetSetTooBig) {
                        if (!_inliner->alwaysWorthInlining(targetCallee->_calleeMethod, NULL)) {
                            calltarget->_isPartialInliningCandidate = false;
                            callSites[i]->removecalltarget(j, tracer(), Callee_Too_Many_Bytecodes);
                            //_analyzedSize = origAnalyzedSize;
                            _realSize = origRealSize;
                            calltarget->addDeadCallee(callSites[i]);
                            j--;
                            _numOfEstimatedCalls--;

                            heuristicTrace(tracer(),
                                "Depth %d: estimateCodeSize skipping too big estimated call and resetting _realSize to "
                                "%d",
                                _recursionDepth, _realSize);
                        }

                        if (comp()->getVisitCount() > HIGH_VISIT_COUNT) {
                            heuristicTrace(tracer(),
                                "Depth %d: estimateCodeSize aborting due to high comp()->getVisitCount() of %d",
                                _recursionDepth, comp()->getVisitCount());
                            return returnCleanup(ECS_VISITED_COUNT_THRESHOLD_EXCEEDED);
                        }
                    }

                    _recursionDepth--;
                } else {
                    heuristicTrace(tracer(),
                        "Depth %d: estimateCodeSize aborting due to _analyzedSize: %d > sizeThreshold: %d",
                        _recursionDepth, _analyzedSize, sizeThreshold);
                    break;
                }
            }

            if (callSites[i]
                    ->numTargets()) // only add a callSite once, even though it may have more than one call target.
            {
                calltarget->addCallee(callSites[i]);
                heuristicTrace(tracer(),
                    "Depth %d: Subtracting %d from analyzed and real size to account for eliminating call",
                    _recursionDepth, bci.estimatedCodeSize());
                if (_analyzedSize > bci.estimatedCodeSize())
                    _analyzedSize -= bci.estimatedCodeSize(); // subtract what we added before for the size of the call
                                                              // instruction
                if (_realSize > bci.estimatedCodeSize())
                    _realSize -= bci.estimatedCodeSize();
            }
        }
    }

    if (callTargetIsForceInline) {
        heuristicTrace(tracer(),
            "Depth %d: Restoring analyzed size from %d to pre-analysis size %d because the analyzed method %s is "
            "always worth inlining",
            _recursionDepth, _analyzedSize, initialAnalyzedSize, callerName);
        _analyzedSize = initialAnalyzedSize;
        _realSize = initialRealSize;
    }

    auto partialSizeBeforeAdjustment = calltarget->_partialSize;

    if (adjustEstimateForStringCompression(calltarget->_calleeMethod, calltarget->_partialSize,
            STRING_COMPRESSION_ADJUSTMENT_FACTOR)) {
        heuristicTrace(tracer(),
            "*** Depth %d: Adjusting partial size for %s because of string compression from %d to %d", _recursionDepth,
            callerName, partialSizeBeforeAdjustment, calltarget->_partialSize);
    }

    if (adjustEstimateForMethodInvoke(calltarget->_calleeMethod, calltarget->_partialSize,
            METHOD_INVOKE_ADJUSTMENT_FACTOR)) {
        heuristicTrace(tracer(),
            "*** Depth %d: Adjusting partial size for %s because of java/lang/reflect/Method.invoke from %d to %d",
            _recursionDepth, callerName, partialSizeBeforeAdjustment, calltarget->_partialSize);
    }

    auto fullSizeBeforeAdjustment = calltarget->_fullSize;

    if (adjustEstimateForStringCompression(calltarget->_calleeMethod, calltarget->_fullSize,
            STRING_COMPRESSION_ADJUSTMENT_FACTOR)) {
        heuristicTrace(tracer(), "*** Depth %d: Adjusting full size for %s because of string compression from %d to %d",
            _recursionDepth, callerName, fullSizeBeforeAdjustment, calltarget->_fullSize);
    }

    if (adjustEstimateForMethodInvoke(calltarget->_calleeMethod, calltarget->_fullSize,
            METHOD_INVOKE_ADJUSTMENT_FACTOR)) {
        heuristicTrace(tracer(),
            "*** Depth %d: Adjusting full size for %s because of java/lang/reflect/Method.invoke from %d to %d",
            _recursionDepth, callerName, fullSizeBeforeAdjustment, calltarget->_fullSize);
    }

    auto realSizeBeforeAdjustment = _realSize;

    if (adjustEstimateForStringCompression(calltarget->_calleeMethod, _realSize,
            STRING_COMPRESSION_ADJUSTMENT_FACTOR)) {
        heuristicTrace(tracer(), "*** Depth %d: Adjusting real size for %s because of string compression from %d to %d",
            _recursionDepth, callerName, realSizeBeforeAdjustment, _realSize);
    }

    if (adjustEstimateForMethodInvoke(calltarget->_calleeMethod, _realSize, METHOD_INVOKE_ADJUSTMENT_FACTOR)) {
        heuristicTrace(tracer(),
            "*** Depth %d: Adjusting real size for %s because of java/lang/reflect/Method.invoke from %d to %d",
            _recursionDepth, callerName, realSizeBeforeAdjustment, _realSize);
    }

    reduceDAAWrapperCodeSize(calltarget);

    /****************** PHASE 5: Figure out if We're really going to do a partial Inline and add whatever we do to the
     * realSize. *******************/
    if (isPartialInliningCandidate(calltarget, &callBlocks)) {
        logprintf(comp()->getOption(TR_TraceBFGeneration), comp()->log(),
            "Call Target %s is a partial inline Candidate with a partial size of %d", callerName,
            calltarget->_partialSize);

        heuristicTrace(tracer(),
            "*** Depth %d: ECS end for target %p signature %s. It is a partial inline Candidate with a partial size of "
            "%d",
            _recursionDepth, calltarget, callerName, calltarget->_partialSize);
        _realSize += calltarget->_partialSize;
    } else {
        heuristicTrace(tracer(),
            "*** Depth %d: ECS end for target %p signature %s. It is a full inline Candidate with a full size of %d",
            _recursionDepth, calltarget, callerName, calltarget->_fullSize);
        _realSize += calltarget->_fullSize;
    }

    heuristicTrace(tracer(),
        "--- Depth %d: Checking _real size vs Size Threshold A second Time: _realSize %d _sizeThreshold %d "
        "sizeThreshold %d ",
        _recursionDepth, _realSize, _sizeThreshold, sizeThreshold);

    if ((!callTargetIsForceInline && _realSize > sizeThreshold)
        || (callTargetIsForceInline && _realSize > analyzedSizeThreshold)) {
        heuristicTrace(tracer(), "*** Depth %d: ECS end for target %p signature %s. real size exceeds Size Threshold",
            _recursionDepth, calltarget, callerName);
        return returnCleanup(ECS_REAL_SIZE_THRESHOLD_EXCEEDED);
    }

    return returnCleanup(ECS_NORMAL);
}

bool TR_J9EstimateCodeSize::reduceDAAWrapperCodeSize(TR_CallTarget *target)
{
    if (target == NULL)
        return false;

    // DAA Wrappers are basically free if intrinsics are on since all they consist of is the slow and fast paths
    if (target->_calleeMethod) {
        bool reduceMarshallingWrapper
            = TR_ResolvedJ9Method::isDAAMarshallingWrapperMethod(target->_calleeMethod->getRecognizedMethod())
            && !comp()->getOption(TR_DisableMarshallingIntrinsics);

        bool reducePackedDecimalWrapper
            = TR_ResolvedJ9Method::isDAAPackedDecimalWrapperMethod(target->_calleeMethod->getRecognizedMethod())
            && !comp()->getOption(TR_DisableMarshallingIntrinsics);

        if (reduceMarshallingWrapper || reducePackedDecimalWrapper) {
            target->_fullSize /= 5;
            target->_partialSize /= 5;

            heuristicTrace(tracer(),
                "DAA: Reducing target %p fullSize to %d and partialSize to %d to increase likelyhood of successful "
                "inlining\n",
                target, target->_fullSize, target->_partialSize);
            return true;
        }
    }

    return false;
}

/******************
 * A graph searching algorithm.  searchItem is the flag type we're looking for, searchPath is the flag type of the path
 * we can go down
 *
 * ***************/

bool TR_J9EstimateCodeSize::graphSearch(TR::CFG *cfg, TR::Block *startBlock, TR::Block::partialFlags searchItem,
    TR::Block::partialFlags searchPath)
{
    TR_BitVector *blocksVisited
        = new (comp()->trStackMemory()) TR_BitVector(cfg->getNextNodeNumber(), comp()->trMemory(), stackAlloc);
    blocksVisited->empty();

    TR_Queue<TR::Block> nodesToBeEvaluated(comp()->trMemory());
    nodesToBeEvaluated.enqueue(startBlock);

    do {
        TR::Block *currentBlock = nodesToBeEvaluated.dequeue();

        if (blocksVisited->get(currentBlock->getNumber()))
            continue;
        blocksVisited->set(currentBlock->getNumber());

        if (currentBlock->getPartialFlags().testAny(searchItem))
            return true;

        for (auto e = currentBlock->getSuccessors().begin(); e != currentBlock->getSuccessors().end(); ++e) {
            TR::Block *dest = (*e)->getTo()->asBlock();
            if (dest->getPartialFlags().testAny(searchPath))
                nodesToBeEvaluated.enqueue(dest);
        }
        for (auto e = currentBlock->getExceptionSuccessors().begin(); e != currentBlock->getExceptionSuccessors().end();
             ++e) {
            TR::Block *dest = (*e)->getTo()->asBlock();
            if (dest->getPartialFlags().testAny(searchPath))
                nodesToBeEvaluated.enqueue(dest);
        }
    } while (!nodesToBeEvaluated.isEmpty());

    return false; // did not find the search item
}

/*************************
 * A graph labelling algorithm
 *      TODO: you can add size information in here
 * ***********************/
#define MIN_PARTIAL_FREQUENCY 15

int32_t TR_J9EstimateCodeSize::labelGraph(TR::CFG *cfg, TR_Queue<TR::Block> *unsanitizeableBlocks,
    TR_Queue<TR::Block> *callBlocks)
{
    TR_BitVector *blocksVisited
        = new (comp()->trStackMemory()) TR_BitVector(cfg->getNextNodeNumber(), comp()->trMemory(), stackAlloc);
    blocksVisited->empty();

    int32_t size = 0;
    bool hasAtLeastOneRestartBlock = false;
    TR::Block *startBlock = cfg->getStart()->asBlock();
    TR::Block *endBlock = cfg->getEnd()->asBlock();
    TR_Queue<TR::Block> nodesToBeEvaluated(comp()->trMemory());
    TR_Queue<TR::Block> difficultNodesToBeEvaluated(comp()->trMemory());
    nodesToBeEvaluated.enqueue(endBlock);

    TR::Block *currentBlock = NULL;

    do {
        if (!nodesToBeEvaluated.isEmpty())
            currentBlock = nodesToBeEvaluated.dequeue();
        else if (!difficultNodesToBeEvaluated.isEmpty())
            currentBlock = difficultNodesToBeEvaluated.dequeue();
        else
            TR_ASSERT(0, "Neither Queue has a node left!\n");

        if (blocksVisited->get(currentBlock->getNumber()))
            continue;
        //      blocksVisited->set(currentBlock->getNumber()); // moving this downward a little!

        if (currentBlock->getBlockSize() == -1 && (currentBlock != startBlock && currentBlock != endBlock))
            TR_ASSERT(0, "labelGraph:  a block does not have a valid size!\n");

        // Part 1:  Successor Test:  ensure all my successors have been evaluated first and that they are not all
        // restart blocks.

        bool allRestarts = true;
        bool allVisited = true;
        for (auto e = currentBlock->getSuccessors().begin(); e != currentBlock->getSuccessors().end(); ++e) {
            TR::Block *dest = (*e)->getTo()->asBlock();

            if (!blocksVisited->get(dest->getNumber())) {
                allVisited = false;
                break;
            }

            if (!dest->isRestartBlock()) {
                allRestarts = false;
                break;
            }
        }
        for (auto e = currentBlock->getExceptionSuccessors().begin(); e != currentBlock->getExceptionSuccessors().end();
             ++e) {
            TR::Block *dest = (*e)->getTo()->asBlock();

            if (!blocksVisited->get(dest->getNumber())) {
                allVisited = false;
                //            break;
            }

            if (dest->isPartialInlineBlock()) //(!dest->isRestartBlock())
            {
                //            allRestarts=false;
                //            break;
            }
        }

        if (!allVisited && !currentBlock->isDifficultBlock()) {
            partialTrace(tracer(),
                "Requeueing block into difficult Nodes List %p %d because its successors have not been all visited \n",
                currentBlock, currentBlock->getNumber());
            currentBlock->setIsDifficultBlock();
            difficultNodesToBeEvaluated.enqueue(currentBlock);
            continue;
        } else if (currentBlock->isDifficultBlock()) {
            // assuming all unvisited blocks are restarts.
            // which actually means doing nothing here, since I only mark allRestarts = false if I found a  partial
            // inline block.

            blocksVisited->set(currentBlock->getNumber());

        } else
            blocksVisited->set(currentBlock->getNumber());

        // Part 2: Setting Flags on the Current Block
        int16_t minpartialfreq = MIN_PARTIAL_FREQUENCY;

        if (allRestarts && currentBlock != cfg->getEnd()->asBlock()) {
            currentBlock->setRestartBlock();
            hasAtLeastOneRestartBlock = true;
            if (currentBlock->isPartialInlineBlock()) {
                currentBlock->setPartialInlineBlock(false);
                if (currentBlock != startBlock && currentBlock != endBlock) {
                    if (size > currentBlock->getBlockSize())
                        size -= currentBlock->getBlockSize();
                }
            }
        } else if ((currentBlock->getFrequency() < minpartialfreq || currentBlock->isCold())
            && currentBlock != startBlock && currentBlock != endBlock) {
            currentBlock->setRestartBlock();
            hasAtLeastOneRestartBlock = true;
        } else {
            currentBlock->setPartialInlineBlock();
            if (currentBlock != startBlock && currentBlock != endBlock)
                size += currentBlock->getBlockSize();
        }

        if (currentBlock->isUnsanitizeable())
            unsanitizeableBlocks->enqueue(currentBlock);
        else if (currentBlock->containsCall()) // only need to enqueue it if its not unsanitizeable already
            callBlocks->enqueue(currentBlock);

        // Part 3:  Enqueue all Predecessors

        for (auto e = currentBlock->getPredecessors().begin(); e != currentBlock->getPredecessors().end(); ++e) {
            TR::Block *dest = (*e)->getFrom()->asBlock();
            nodesToBeEvaluated.enqueue(dest);
        }
        for (auto e = currentBlock->getExceptionPredecessors().begin();
             e != currentBlock->getExceptionPredecessors().end(); ++e) {
            TR::Block *dest = (*e)->getFrom()->asBlock();
            nodesToBeEvaluated.enqueue(dest);
        }

        if (currentBlock->isRestartBlock() && currentBlock->isPartialInlineBlock())
            TR_ASSERT(0, "currentBlock is both a restart block AND a partial inline block!\n");

    } while (!nodesToBeEvaluated.isEmpty() || !difficultNodesToBeEvaluated.isEmpty());

    if (!hasAtLeastOneRestartBlock)
        return -1; // this means I should just do a full inline anyways
    return size;
}

#define MIN_PARTIAL_SIZE 100

bool TR_J9EstimateCodeSize::trimBlocksForPartialInlining(TR_CallTarget *calltarget, TR_Queue<TR::Block> *callBlocks)
{
    TR_ASSERT(calltarget->_originatingBlock,
        "trimBlocksForPartialInlining: call target does not have an _originatingBlock set yet!\n");

    if (comp()->getOption(TR_DisablePartialInlining) || calltarget->_calleeMethod->isSynchronized()) {
        calltarget->_isPartialInliningCandidate = false;
        return false;
    }

    TR_Queue<TR::Block> unsanitizeableBlocks(comp()->trMemory());

    int32_t size = labelGraph(calltarget->_cfg, &unsanitizeableBlocks, callBlocks);

    if (tracer()->partialLevel()) {
        partialTrace(tracer(), "Dumping CFG for calltarget %p", calltarget);
        comp()->dumpFlowGraph(comp()->log(), calltarget->_cfg);
    }

    int32_t minpartialsize = MIN_PARTIAL_SIZE;

    if (size > -1 && size + minpartialsize >= calltarget->_fullSize) {
        partialTrace(tracer(),
            " Candidate partial size of %d is too close to full Size of %d to be of any benefit.  Doing a full inline.",
            size, calltarget->_fullSize);
    } else if (size
        > -1) // a size of -1 means we didn't have any restart blocks - so no sense in doing a 'partial' inline
    {
        bool gs = true;
        while (!unsanitizeableBlocks.isEmpty()) {
            TR::Block *aBlock = unsanitizeableBlocks.dequeue();
            if (!aBlock->isRestartBlock()) // if the unsanitizeable block is also a restart block, I don't care who it
                                           // reaches.
            {
                calltarget->_originatingBlock->setIsUnsanitizeable(); // An unsanitizeable block remains in the inline

                gs = !(graphSearch(calltarget->_cfg, aBlock, TR::Block::_restartBlock,
                    (TR::Block::partialFlags)(TR::Block::_partialInlineBlock | TR::Block::_restartBlock)));
                if (!gs) {
                    partialTrace(tracer(),
                        "TrimBlocksForPartialInlining: Unsanitizeable block %p %d can reach a restart block.", aBlock,
                        aBlock->getNumber());
                    break;
                }
            } else
                partialTrace(tracer(), "TrimBlocksForPartialinlining: Unsanitizeable block %p %d is a restart block.",
                    aBlock, aBlock->getNumber());
        }

        if (gs) {
            gs = graphSearch(calltarget->_cfg, calltarget->_cfg->getStart()->asBlock(), TR::Block::_endBlock,
                TR::Block::_partialInlineBlock);
            if (!gs) {
                partialTrace(tracer(), "TrimBlocksForPartialInlining: No Complete Path from Start to End");
            }
        }

        if (!gs) {
            calltarget->_isPartialInliningCandidate = false;
            return false;
        }

        partialTrace(tracer(),
            "TrimBlocksForPartialInlining Found a Candidate.  Setting PartialSize to %d. full size = %d", size,
            calltarget->_fullSize);
        calltarget->_partialSize = size;

        return true;
    } else {
        if (!unsanitizeableBlocks.isEmpty())
            calltarget->_originatingBlock->setIsUnsanitizeable(); // A Full Inline with unsanitizeable blocks
        partialTrace(tracer(),
            "TrimBlocksForPartialInlining: No restart blocks found in candidate. Doing a full inline");
    }

    calltarget->_isPartialInliningCandidate = false;
    return false;
}

void TR_J9EstimateCodeSize::processGraph(TR_CallTarget *calltarget)
{
    TR::CFG *cfg = calltarget->_cfg;
    calltarget->_partialInline = new (comp()->trHeapMemory()) TR_InlineBlocks(_inliner->fe(), _inliner->comp());
    TR_BitVector *blocksVisited
        = new (comp()->trStackMemory()) TR_BitVector(cfg->getNextNodeNumber(), comp()->trMemory(), stackAlloc);
    blocksVisited->empty();

    TR::Block *startBlock = cfg->getStart()->asBlock();
    TR::Block *endBlock = cfg->getEnd()->asBlock();
    TR_Queue<TR::Block> nodesToBeEvaluated(comp()->trMemory());
    nodesToBeEvaluated.enqueue(startBlock);

    do {
        TR::Block *currentBlock = nodesToBeEvaluated.dequeue();

        if (blocksVisited->get(currentBlock->getNumber()))
            continue;
        blocksVisited->set(currentBlock->getNumber());

        if (currentBlock != startBlock && currentBlock != endBlock)
            calltarget->_partialInline->addBlock(currentBlock);

        for (auto e = currentBlock->getSuccessors().begin(); e != currentBlock->getSuccessors().end(); ++e) {
            TR::Block *dest = (*e)->getTo()->asBlock();
            if (dest->isPartialInlineBlock())
                nodesToBeEvaluated.enqueue(dest);
        }
        for (auto e = currentBlock->getExceptionSuccessors().begin(); e != currentBlock->getExceptionSuccessors().end();
             ++e) {
            TR::Block *dest = (*e)->getTo()->asBlock();
            if (dest->isPartialInlineBlock())
                nodesToBeEvaluated.enqueue(dest);

            calltarget->_partialInline->addExceptionBlock(
                dest); // only partial blocks will be processed.  any exception block reachable from a partial block
                       // needs to be dealt with.
        }

    } while (!nodesToBeEvaluated.isEmpty());
}

/***************************************
 * isPartialInliningCandidate()
 * Checks any call blocks as being unsanitizeable and if they can reach a restart
 * Generates the list of TR_InlineBlocks that are to be inlined.
 * ***************************************/

bool TR_J9EstimateCodeSize::isPartialInliningCandidate(TR_CallTarget *calltarget, TR_Queue<TR::Block> *callBlocks)
{
    if (!calltarget->_isPartialInliningCandidate)
        return false;

    while (!callBlocks->isEmpty()) {
        TR::Block *callBlock = callBlocks->dequeue();

        if (callBlock->isUnsanitizeable() && !callBlock->isRestartBlock()) {
            calltarget->_originatingBlock->setIsUnsanitizeable();
            bool result = graphSearch(calltarget->_cfg, callBlock, TR::Block::_restartBlock,
                (TR::Block::partialFlags)(TR::Block::_partialInlineBlock | TR::Block::_restartBlock));
            if (result) // unsanitizeable block can reach a restart block
            {
                calltarget->_isPartialInliningCandidate = false;
                return false;
            }
        }
    }

    // we have a partial inlining candidate at this point.  Now walk the graph and all P blocks to TR_InlineBlocks

    processGraph(calltarget);

    return true;
}
