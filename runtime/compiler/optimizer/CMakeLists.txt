################################################################################
#Copyright IBM Corp.and others 2017
#
#This program and the accompanying materials are made available under
#the terms of the Eclipse Public License 2.0 which accompanies this
#distribution and is available at https: // www.eclipse.org/legal/epl-2.0/
# or the Apache License, Version 2.0 which accompanies this distribution and
#is available at https: // www.apache.org/licenses/LICENSE-2.0.
#
#This Source Code may also be made available under the following
#Secondary Licenses when the conditions for such availability set
#forth in the Eclipse Public License, v.2.0 are satisfied : GNU
#General Public License, version 2 with the GNU Classpath
#Exception[1] and GNU General Public License, version 2 with the
#OpenJDK Assembly Exception[2].
#
#[1] https: //www.gnu.org/software/classpath/license.html
#[2] https: //openjdk.org/legal/assembly-exception.html
#
#SPDX - License - Identifier : EPL - 2.0 OR Apache - 2.0 OR GPL - 2.0 - only WITH Classpath - exception - 2.0 OR GPL \
    - 2.0 - only WITH OpenJDK - assembly - exception - 1.0
    ################################################################################

    j9jit_files(optimizer / AllocationSinking.cpp optimizer / BoolArrayStoreTransformer.cpp optimizer
        / CatchBlockProfiler.cpp optimizer / DataAccessAccelerator.cpp optimizer / DynamicLiteralPool.cpp optimizer
        / EscapeAnalysis.cpp optimizer / EscapeAnalysisTools.cpp optimizer / EstimateCodeSize.cpp optimizer
        / FearPointAnalysis.cpp optimizer / HandleRecompilationOps.cpp optimizer / HCRGuardAnalysis.cpp optimizer
        / HotFieldMarking.cpp optimizer / IdiomRecognition.cpp optimizer / IdiomRecognitionUtils.cpp optimizer
        / IdiomTransformations.cpp optimizer / InlinerTempForJ9.cpp optimizer / InterProceduralAnalyzer.cpp optimizer
        / J9CFGSimplifier.cpp optimizer / J9EstimateCodeSize.cpp optimizer / InterpreterEmulator.cpp optimizer
        / J9Inliner.cpp optimizer / J9LocalCSE.cpp optimizer / J9OptimizationManager.cpp optimizer
        / J9Optimizer.cpp optimizer / J9RecognizedCallTransformer.cpp optimizer / J9Simplifier.cpp optimizer
        / J9SimplifierHandlers.cpp optimizer / J9SimplifierHelpers.cpp optimizer / J9TransformUtil.cpp optimizer
        / J9ValuePropagation.cpp optimizer / JProfilingBlock.cpp optimizer / JProfilingValue.cpp optimizer
        / JProfilingRecompLoopTest.cpp optimizer / JitProfiler.cpp optimizer / LiveVariablesForGC.cpp optimizer
        / LoopAliasRefiner.cpp optimizer / MonitorElimination.cpp optimizer / NewInitialization.cpp optimizer
        / OSRGuardAnalysis.cpp optimizer / OSRGuardInsertion.cpp optimizer / OSRGuardRemoval.cpp optimizer
        / PreEscapeAnalysis.cpp optimizer / PostEscapeAnalysis.cpp optimizer / ProfileGenerator.cpp optimizer
        / ReachabilityFenceSinking.cpp optimizer / SequentialStoreSimplifier.cpp optimizer
        / SignExtendLoads.cpp optimizer / SPMDParallelizer.cpp optimizer / SPMDPreCheck.cpp optimizer
        / StaticFinalFieldFolding.cpp optimizer / StringBuilderTransformer.cpp optimizer / StringPeepholes.cpp optimizer
        / UnsafeFastPath.cpp optimizer / VarHandleTransformer.cpp optimizer / MethodHandleTransformer.cpp optimizer
        / VectorAPIExpansion.cpp optimizer / VPBCDConstraint.cpp optimizer / TreeLowering.cpp)
