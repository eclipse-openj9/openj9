/*
 * Copyright IBM Corp. and others 2026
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
 */
package jit.test.tr.loopVersioner;

/**
 * v10 (LarRepro14) - v7.3's pad10 combined-pass recipe + the missing GVP-side
 * structure invalidation that the failing compile had and ours lacked.
 *
 * THE MISSING INGREDIENT (v9 conclusion): the versioner can only replace a
 * parent region's ENTRY when the versioner pass itself rebuilds the structure
 * (structure NULL at its start). Every loop group is ordered IVA -> canon ->
 * [GVP] -> versioner, so the only pass that can invalidate between the last
 * canon and the versioner is the group's own GVP. Our v7-v9 shapes never did
 * because they contain no call that GVP's delayed inliner can take.
 *
 * THE v10 LEVER: GVP's delayed inliner. OMR::ValuePropagation::
 * doDelayedTransformations (OMRValuePropagation.cpp:6990-7060) takes the calls
 * VP devirtualized (receiver constrained to a FIXED class) and hands them to
 * TR_InlineCall - a TR_DumbInliner with a <=90-bytecode cap at hot and a
 * >=750 block-frequency gate (TR_minInliningFreqDuringVP). Every successful
 * inline invalidates the caller's structure (Inliner.cpp:4819,
 * callerCFG->setStructure(0)) and GVP never rebuilds it, so the structure is
 * NULL at the end of any GVP pass that inlined something.
 *
 * The chain is nested one level per method, every inner receiver is a
 * CBase-typed parm guarded INSIDE its callee (so the delayed inline's own
 * recursion cannot target the inner sites - the first v10 attempt lost the
 * chain to exactly that recursion), and the delayed inliner runs at the END of
 * each GVP pass, so each GVP pass devirtualizes and inlines at most one level.
 * With the count=0 hot strategy's GVPs before LAR (passes 45, 53 and 94 in the
 * first attempt's numbering; 94 = the LAR-group GVP, the last pass before LAR):
 *   GVP 45 devirtualizes+inlines w1 -> reveals the guarded w2 site
 *   GVP 53 devirtualizes+inlines w2 -> reveals the guarded w3 site
 *   GVP 94 devirtualizes+inlines w3 -> INVALIDATES the structure at pass end
 *   LAR 95 starts with "(Doing structural analysis)".
 * (A fourth level w4 is leaf insurance against a pass-count shift; if a fourth
 * GVP ever runs before LAR it consumes w4 instead and the last inline still
 * lands in the LAR-group GVP.)
 *
 * The L1 site must be invisible to the EARLY inliner (pass 16): the receiver
 * is a parm statically typed to the non-final CBase with two LOADED
 * implementors (CA, CB - main instantiates CB before the compile so CHA sees
 * a polymorphic site), and a count=0 compile has no profile, so the early
 * inliner leaves the invokevirtual alone. VP pins the class inside the
 * instanceof-CA guard (CA is final, so the guarded constraint is exact). The
 * inner sites are CBase-typed parms guarded inside their callees, so they are
 * invisible to every target finder until the level above them has been VP-
 * inlined and the next GVP walk has pinned the guarded receiver.
 *
 * Everything else is v7.3's pad10: compressNat (parm variant) and
 * compressNat2 (fresh variant) give the degenerate non-aliasing byte[]/char[]
 * versionings, blendNat3 twice gives the privatization retrial shape, and the
 * whole body (1242 blocks at LAR time in the v7 runs) keeps the first
 * versioned loop's pre-header at the head of a >=100-node tail - the
 * findRegions minimum for a proper acyclic region (StructuralAnalysis.cpp:
 * "if (regionNodes.elementCount() < 100) return NULL"), which is what lets a
 * canon-era pre-header (high block number, processed first in findRegions'
 * descending order) win the region race and become a region ENTRY entered
 * from a plain block.
 *
 * Run (0.61 build with the promoted replacePart fatal assert):
 *   java -Xjit:count=0,optLevel=hot,limit={LarRepro14.pad10(*},disableAsyncCheckVersioning,optDetails,traceLoopAliasRefiner,traceGlobalVP,traceInlining,paranoidOptCheck,log=lar14.log LarRepro14
 * If the VP inline is frequency-blocked (log: "Do not inline call at ...:
 * block frequency N < 750"), retry with TR_minInliningFreqDuringVP=0 in the
 * environment.
 *
 * THE HIT: the JVM aborts with the promoted fatal assert
 *   "cannot replace the entry node in N with node M"  (Structure.cpp replacePart)
 * at LAR 95's versioning moment. Without the assert, the same state GPFs at
 * the next GVP's use/def build.
 */
public class LarRepro14 {

    private static final char[] TABLE = "0123456789abcdef".toCharArray();

    /**
     * v10.6: the UNTWINNED loop - fresh arrays with CONSTANT lengths (4096)
     * and a CONSTANT loop bound. GVP (pass 45, the absolute path: the fresh
     * allocations' lengths are the known constant 4096 and the loop test
     * bounds i by the same constant) removes every BNDCHK long before the
     * standalone versioner (pass 82) runs; the loop also touches no statics
     * (no invariant-load privatization - the v10.5 lesson: static-final
     * arrays alone still gave versioner 82 a privatization reason), has no
     * invariant conditional, and no inlined-call guard. Every leg of the
     * versioner's versioning condition (LoopVersioner.cpp:573-580) is then
     * false and the loop is left UNVERSIONED - a single natural loop at LAR
     * time. Its canon-93 pre-header then dominates the guard tail
     * (>=100 reduced nodes) and becomes a proper region's ENTRY in the
     * LAR-time rebuild.
     */
    static int degenerateConst(byte[] dstB, char[] srcC) {
        for (int j = 0; j < 64; j++) // partial init: no srcC load folds to the default zero
            srcC[j] = (char) ('a' + j);
        int k = 0;
        for (int i = 0; i < 4096; i++) { // constant bound == both arrays' length
            dstB[i] = (byte) srcC[i]; // bstorei (Int8) <- sloadi (Int16): the non-aliasing pair
            if (srcC[i] == 'K') // data-dependent branch (NOT loop-invariant)
                k += 7;
        }
        return k;
    }

    /** v7: publishes the fresh byte[] so its stores survive DSE. */
    static byte[] escapeSink;

    /** v10.6: second sink (b2's publication must not be overwritten). */
    static Object escapeSink2;

    /** v10: keeps the chain objects observable (defeats DSE on the chain). */
    static Object chainSink;

    // ------------------------------------------------------------------
    // v10: the VP-devirtualizable virtual chain
    // ------------------------------------------------------------------

    /** Non-final base with two implementors: every chain call site is statically polymorphic. */
    static class CBase {
        int w1(int x, CBase p2, CBase p3, CBase p4) { return x + 1; }
        int w2(int x, CBase p3, CBase p4) { return x + 2; }
        int w3(int x, CBase p4) { return x + 3; }
        int w4(int x) { return x + 4; }
    }

    /**
     * The implementor every receiver actually is (final: an instanceof guard on it
     * yields an EXACT constraint for VP). The chain is PARM-THREADED and every
     * inner receiver is guarded INSIDE its callee:
     *
     *  - the call sites are statically CBase-typed with two loaded implementors,
     *    so the dumb inliner's recursion (which found NonoverriddenTest targets
     *    on final-class receivers in the first v10 attempt and collapsed the
     *    whole chain inside GVP 45's single delayed inline) cannot create a
     *    target for them;
     *  - the guard lives in the callee's body, so it is not part of the caller's
     *    prex argInfo either - only VP's own walk, one pass after the level was
     *    revealed by the previous inline, can pin the receiver and devirtualize.
     *
     * Four levels for robustness against pass-count drift (the count=0 hot
     * strategy ran three GVPs before LAR in the first attempt: 45, 53, 94; a
     * fourth GVP would simply consume the leaf one pass earlier - the LAST
     * inline always lands in the LAR-group GVP, the only pass between the last
     * canon and LAR).
     */
    static final class CA extends CBase {
        int s;
        CA(int s) { this.s = s; }

        @Override
        int w1(int x, CBase p2, CBase p3, CBase p4) { // L1 target (VP pass A)
            if (!(p2 instanceof CA))
                return 0;
            return p2.w2(x + 4, p3, p4) + (x & 0xF) + s; // L2 site
        }

        @Override
        int w2(int x, CBase p3, CBase p4) { // L2 target (VP pass B)
            if (!(p3 instanceof CA))
                return 1;
            return p3.w3(x + 5, p4) + (x & 0x17) + s; // L3 site
        }

        @Override
        int w3(int x, CBase p4) { // L3 target (VP pass C - the LAR-group GVP)
            if (!(p4 instanceof CA))
                return 2;
            return p4.w4(x + 6) + (x & 0x1B) + s; // L4 site (leaf insurance)
        }

        @Override
        int w4(int x) { // L4 target
            return (x ^ s) + (x & 7) + 1;
        }
    }

    /** Second implementor: keeps every chain site polymorphic for CHA. */
    static final class CB extends CBase {
        @Override
        int w1(int x, CBase p2, CBase p3, CBase p4) { return x - 11; }
        @Override
        int w2(int x, CBase p3, CBase p4) { return x - 12; }
        @Override
        int w3(int x, CBase p4) { return x - 13; }
        @Override
        int w4(int x) { return x - 14; }
    }

    // ------------------------------------------------------------------
    // v7.3 loop shapes (unchanged)
    // ------------------------------------------------------------------

    static int compressNat(byte[] dstB, char[] srcC, int n) {
        int k = 0;
        try {
            for (int i = 0; i < n; i++) {
                dstB[i] = (byte) srcC[i]; // sloadi (Int16) -> i2b -> bstorei (Int8)
                if (srcC[i] == 'Z') // never taken at runtime
                    k += 2;
            }
        } catch (ArrayIndexOutOfBoundsException e) {
            k += 5;
        }
        return k;
    }

    static int compressNat2(byte[] dstB, char[] srcC, int n) {
        for (int j = 0; j < 16; j++) // partial init: no load folds to default 0
            srcC[j] = (char) ('a' + j);
        int k = 0;
        for (int i = 0; i < n; i++) {
            dstB[i] = (byte) srcC[i];
            if (srcC[i] == 'Q') // never taken at runtime
                k += 3;
        }
        return k;
    }

    static int blendNat3(char[] dst, char[] src, char[] marker, int n) {
        int k = 0;
        try {
            for (int i = 0; i < n; i++) {
                char v = TABLE[i & 0xF]; // masked static load: check-free known object
                dst[i] = v; // store on the fresh dst: check-free once inlined
                if (v == 'Z') // never taken at runtime
                    k += i ^ 0x5a;
                if (src == marker) // invariant parm-vs-parm compare
                    k++;
            }
        } catch (ArrayIndexOutOfBoundsException e) {
            k += 2;
        }
        return k;
    }

    // ------------------------------------------------------------------
    // pad10: the driven method (its compilation always contains the loops)
    // ------------------------------------------------------------------

    static int pad10(byte[] b, char[] c, char[] s, char[] m, int n, CBase cb, CBase cb2, CBase cb3, CBase cb4) {
        // v7.3 body: degenerate shapes first, then the retrial shape twice.
        // These loops all get twinned by the standalone versioner (pass 82)
        // - that is fine; the LAR versioner only hits the entry-replacement
        // path on the UNTWINNED last loop below.
        int r1 = compressNat(b, c, n); // parm variant
        char[] c2 = new char[n]; // fresh arrays: check-free by construction
        byte[] b2 = new byte[n];
        int r2 = compressNat2(b2, c2, n); // fresh variant
        escapeSink = b2; // publish b2: keeps its stores alive
        char[] dst = new char[n]; // fresh dst for blendNat3 (v7.3 shape)
        int r3 = blendNat3(dst, s, m, n);
        char[] dst2 = new char[n]; // second inlined copy of the retrial shape
        int r4 = blendNat3(dst2, s, m, n);

        // v10.6: the UNTWINNED degenerate loop, LAST in the body. Versioner 82
        // has no reason to version it (check-free via the constant bound and
        // constant-length fresh arrays, no statics, no invariant conditional,
        // no inlined-call guard), so at the LAR-time structural rebuild it is
        // a single natural loop whose canon-93 pre-header dominates
        // everything below - the guard tail and the chain - well past
        // findRegions' 100-node minimum. That pre-header becomes a proper
        // region's ENTRY entered from a plain block, and LAR's versioning of
        // this loop takes versionNaturalLoop's replacePart entry path.
        // v10.8: the chain, BEFORE the untwinned loop. Position is irrelevant to
        // the GVP-side invalidation (any successful delayed inline at the
        // LAR-group GVP invalidates the whole structure), but placing it last
        // keeps its VP-inline blocks (created at passes 45-94, the highest
        // block numbers in the method) dominating only the tiny epilogue, so
        // no region forms at a chain block ahead of the untwinned loop's
        // pre-header in findRegions' descending order. The guard diamond also
        // sits after everything the pre-header must dominate.
        int acc;
        if (cb instanceof CA) {
            acc = cb.w1((r4 & 0xF) + 1, cb2, cb3, cb4); // L1: statically polymorphic site
        } else {
            acc = 5;
        }
        byte[] b3 = new byte[4096];
        char[] c3 = new char[4096];
        int r5 = degenerateConst(b3, c3);
        escapeSink2 = b3; // publish b3: keeps the degenerate loop's stores alive

        // v10.3: the guard tail - ~60 never/mostly-never-taken-branch
        // diamonds of straight-line code after the last loop. In the LAR-time
        // structural rebuild (after the GVP-94 invalidation), a versioned
        // loop's pre-header only becomes its own proper acyclic region when
        // its single-entry forward chain reaches findRegions' 100-node minimum
        // (StructuralAnalysis.cpp: "if (regionNodes.elementCount() < 100)
        // return NULL"). Without the tail the whole method tail collapses into
        // one big region whose entry is an early merge block, every pre-header
        // is a NON-entry inside it, and versionNaturalLoop's replacePart takes
        // the safe path (observed: region 80 swallowing loops 215/197/133/62/
        // 153/46/171/28/31/16, no assert). The tail blocks are ILGen-numbered
        // (low), so in findRegions' descending processing order the canon-era
        // pre-header of the last versioned loop is processed first and wins
        // the region race.
        int t = r1 + (r2 << 1) + (r3 << 2) + (r4 << 3) + r5;
        // v10.9: calibrated guard tail (47 flat + 1 nested parity guard).
        if ((t & 0x55555555) != 0) t ^= 0xAAAAAAAB;
        if ((t & 0xAAAAAAAA) != 0) t ^= 0x55555557;
        if ((t & 0x55555555) != 0) t ^= 0x2AAAAAAB;
        if ((t & 0xAAAAAAAA) != 0) t ^= 0x15555555;
        if ((t & 0x55555555) != 0) t ^= 0xAAAAAAAF;
        if ((t & 0xAAAAAAAA) != 0) t ^= 0x55555557;
        if ((t & 0x55555555) != 0) t ^= 0x2AAAAAAF;
        if ((t & 0xAAAAAAAA) != 0) t ^= 0x1555555D;
        if ((t & 0x55555555) != 0) t ^= 0xAAAAAAAB;
        if ((t & 0xAAAAAAAA) != 0) t ^= 0x5555555F;
        if ((t & 0x55555555) != 0) t ^= 0x2AAAAAAB;
        if ((t & 0xAAAAAAAA) != 0) t ^= 0x1555555D;
        if ((t & 0x55555555) != 0) t ^= 0xAAAAAAAF;
        if ((t & 0xAAAAAAAA) != 0) t ^= 0x5555555F;
        if ((t & 0x55555555) != 0) t ^= 0x2AAAAAAF;
        if ((t & 0xAAAAAAAA) != 0) t ^= 0x15555555;
        if ((t & 0x55555555) != 0) t ^= 0xAAAAAABB;
        if ((t & 0xAAAAAAAA) != 0) t ^= 0x55555557;
        if ((t & 0x55555555) != 0) t ^= 0x2AAAAABB;
        if ((t & 0xAAAAAAAA) != 0) t ^= 0x15555555;
        if ((t & 0x55555555) != 0) t ^= 0xAAAAAABF;
        if ((t & 0xAAAAAAAA) != 0) t ^= 0x55555557;
        if ((t & 0x55555555) != 0) t ^= 0x2AAAAABF;
        if ((t & 0xAAAAAAAA) != 0) t ^= 0x1555555D;
        if ((t & 0x55555555) != 0) t ^= 0xAAAAAABB;
        if ((t & 0xAAAAAAAA) != 0) t ^= 0x5555555F;
        if ((t & 0x55555555) != 0) t ^= 0x2AAAAABB;
        if ((t & 0xAAAAAAAA) != 0) t ^= 0x1555555D;
        if ((t & 0x55555555) != 0) t ^= 0xAAAAAABF;
        if ((t & 0xAAAAAAAA) != 0) t ^= 0x5555555F;
        if ((t & 0x55555555) != 0) t ^= 0x2AAAAABF;
        if ((t & 0xAAAAAAAA) != 0) t ^= 0x15555575;
        if ((t & 0x55555555) != 0) t ^= 0xAAAAAAAB;
        if ((t & 0xAAAAAAAA) != 0) t ^= 0x55555577;
        if ((t & 0x55555555) != 0) t ^= 0x2AAAAAAB;
        if ((t & 0xAAAAAAAA) != 0) t ^= 0x15555575;
        if ((t & 0x55555555) != 0) t ^= 0xAAAAAAAF;
        if ((t & 0xAAAAAAAA) != 0) t ^= 0x55555577;
        if ((t & 0x55555555) != 0) t ^= 0x2AAAAAAF;
        if ((t & 0xAAAAAAAA) != 0) t ^= 0x1555557D;
        if ((t & 0x55555555) != 0) t ^= 0xAAAAAAAB;
        if ((t & 0xAAAAAAAA) != 0) t ^= 0x5555557F;
        if ((t & 0x55555555) != 0) t ^= 0x2AAAAAAB;
        if ((t & 0xAAAAAAAA) != 0) t ^= 0x1555557D;
        if ((t & 0x55555555) != 0) t ^= 0xAAAAAAAF;
        if ((t & 0xAAAAAAAA) != 0) t ^= 0x5555557F;
        if ((t & 0x55555555) != 0) t ^= 0x2AAAAAAF;
        if ((t & 0x0000FF00) != 0) { if ((t & 0x00FF0000) != 0) t ^= 0x0000000F; }
        return t + r5 + acc;
    }

    public static void main(String[] args) {
        int tl = TABLE.length; // class init before the compile (known object)
        long sink = 0;
        int bigN = 8_000_000;
        byte[] byteDst = new byte[bigN];
        char[] bigSrc = new char[bigN];
        for (int i = 0; i < bigN; i++)
            bigSrc[i] = (char) ('A' + (i & 0xF));
        char[] marker = new char[bigN]; // distinct from bigSrc: src == marker stays unfolded
        CBase chainObj = new CA(7);
        CBase chainObj2 = new CA(8);
        CBase chainObj3 = new CA(9);
        CBase chainObj4 = new CA(10);
        new CB(); // CB must be LOADED before the compile (CHA sees two implementors)
        long t0 = System.currentTimeMillis();
        long calls = 0;
        while (System.currentTimeMillis() - t0 < 2000) {
            sink += pad10(byteDst, bigSrc, bigSrc, marker, bigN, chainObj, chainObj2, chainObj3, chainObj4);
            calls++;
        }
        System.out.println("sink=" + sink + " calls=" + calls + " tl=" + tl
                + " chainSink=" + (chainSink == null ? -1 : 1));
    }
}
