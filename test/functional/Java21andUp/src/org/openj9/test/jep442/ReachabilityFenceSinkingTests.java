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
package org.openj9.test.jep442;

import java.lang.ref.Reference;
import java.lang.ref.WeakReference;

import org.testng.Assert;
import org.testng.annotations.Test;

/**
 * Tests Reference.reachabilityFence() sinking out of loops across different loop-exit
 * patterns using explicit Reference.reachabilityFence() calls and WeakReference +
 * System.gc() liveness checks:
 *  - normal loop exit (StartOfBlock)
 *  - normal exit to a block shared with a path outside the loop (SplitEdge)
 *  - direct return from inside the loop (BeforeLastTree)
 *  - exception exit to a catch block only reached from the loop (StartOfBlock)
 *  - exception exit to a catch block also reached from outside the loop (SplitEdge)
 *  - uncaught exception exit leaving the method (CatchEnd)
 *  - nested loops
 *  - null-guarded aloadi(aload base) on an early exit when base is null
 */
@Test(groups = { "level.sanity" })
public class ReachabilityFenceSinkingTests {
	private static final int WARMUP_ITERS = 20_000;
	private static final int GC_START_ITER = WARMUP_ITERS - 10;
	private static final int LOOP_LEN = 1000;
	private static final int GC_AT = 250;
	private static final int EXIT_AT = 500;
	private static volatile int sink;

	@Test
	public void test_normalExit() {
		for (int i = 0; i < WARMUP_ITERS; i++) {
			loopNormalExit(i >= GC_START_ITER);
		}
	}

	private static void loopNormalExit(boolean triggerGC) {
		Object obj = new Object();
		WeakReference<Object> weak = new WeakReference<>(obj);
		int sum = 0;
		for (int i = 0; i < LOOP_LEN; i++) {
			if (triggerGC && i == GC_AT) {
				System.gc();
			}
			sum += i;
			Reference.reachabilityFence(obj);
		}
		sink = sum;
		Assert.assertNotNull(weak.get(), "Object collected before normal loop exit");
	}

	@Test
	public void test_sharedNormalExit() {
		for (int i = 0; i < WARMUP_ITERS; i++) {
			loopSharedNormalExit((i & 31) == 0, (i & 15) == 0, i >= GC_START_ITER);
		}
	}

	private static void loopSharedNormalExit(boolean skipLoop, boolean earlyBreak, boolean triggerGC) {
		Object obj = new Object();
		WeakReference<Object> weak = new WeakReference<>(obj);
		int sum = 0;
		if (!skipLoop) {
			for (int i = 0; i < LOOP_LEN; i++) {
				if (triggerGC && i == GC_AT) {
					System.gc();
				}
				if (earlyBreak && i == EXIT_AT) {
					break;
				}
				sum += i;
				Reference.reachabilityFence(obj);
			}
		}
		/* Merge block reachable from both inside and outside the loop (SplitEdge). */
		sink = sum;
		if (!skipLoop) {
			Assert.assertNotNull(weak.get(), "Object collected before shared normal loop exit");
		}
	}

	@Test
	public void test_directReturnExit() {
		for (int i = 0; i < WARMUP_ITERS; i++) {
			WeakReference<Object> weak = loopDirectReturn((i & 15) == 0, i >= GC_START_ITER);
			Assert.assertNotNull(weak.get(), "Object collected before direct return exit");
		}
	}

	private static WeakReference<Object> loopDirectReturn(boolean earlyReturn, boolean triggerGC) {
		Object obj = new Object();
		WeakReference<Object> weak = new WeakReference<>(obj);
		int sum = 0;
		for (int i = 0; i < LOOP_LEN; i++) {
			if (triggerGC && i == GC_AT) {
				System.gc();
			}
			if (earlyReturn && i == EXIT_AT) {
				sink = sum;
				return weak;
			}
			sum += i;
			Reference.reachabilityFence(obj);
		}
		sink = sum;
		return weak;
	}

	@Test
	public void test_loopOnlyCatchExit() {
		for (int i = 0; i < WARMUP_ITERS; i++) {
			loopOnlyCatch((i & 15) == 0, i >= GC_START_ITER);
		}
	}

	private static void loopOnlyCatch(boolean doThrow, boolean triggerGC) {
		Object obj = new Object();
		WeakReference<Object> weak = new WeakReference<>(obj);
		int sum = 0;
		try {
			for (int i = 0; i < LOOP_LEN; i++) {
				if (triggerGC && i == GC_AT) {
					System.gc();
				}
				if (doThrow && i == EXIT_AT) {
					throw new ArithmeticException("loop exit");
				}
				sum += i;
				Reference.reachabilityFence(obj);
			}
		} catch (ArithmeticException e) {
			sum += 1;
		}
		sink = sum;
		Assert.assertNotNull(weak.get(), "Object collected before loop-only catch exit");
	}

	@Test
	public void test_sharedCatchExit() {
		for (int i = 0; i < WARMUP_ITERS; i++) {
			loopSharedCatch((i & 63) == 0, (i & 15) == 0, i >= GC_START_ITER);
		}
	}

	private static void loopSharedCatch(boolean throwBefore, boolean doThrow, boolean triggerGC) {
		Object obj = new Object();
		WeakReference<Object> weak = new WeakReference<>(obj);
		int sum = 0;
		try {
			if (throwBefore) {
				throw new ArithmeticException("before loop");
			}
			for (int i = 0; i < LOOP_LEN; i++) {
				if (triggerGC && i == GC_AT) {
					System.gc();
				}
				if (doThrow && i == EXIT_AT) {
					throw new ArithmeticException("inside loop");
				}
				sum += i;
				Reference.reachabilityFence(obj);
			}
		} catch (ArithmeticException e) {
			sum += 2;
		}
		sink = sum;
		if (!throwBefore) {
			Assert.assertNotNull(weak.get(), "Object collected before shared catch exit");
		}
	}

	@Test
	@SuppressWarnings("unchecked")
	public void test_uncaughtExceptionExit() {
		int[] arr = new int[LOOP_LEN];
		WeakReference<Object>[] out = new WeakReference[1];
		for (int i = 0; i < WARMUP_ITERS; i++) {
			boolean doOOB = (i & 15) == 0;
			try {
				loopUncaughtException(arr, out, doOOB, i >= GC_START_ITER);
				Assert.assertFalse(doOOB, "Expected ArrayIndexOutOfBoundsException");
			} catch (ArrayIndexOutOfBoundsException expected) {
				Assert.assertTrue(doOOB, "Unexpected ArrayIndexOutOfBoundsException");
			}
			Assert.assertNotNull(out[0].get(), "Object collected before uncaught exception exit");
		}
	}

	private static void loopUncaughtException(int[] arr, WeakReference<Object>[] out, boolean doOOB, boolean triggerGC) {
		Object obj = new Object();
		out[0] = new WeakReference<>(obj);
		int sum = 0;
		for (int i = 0; i < arr.length; i++) {
			if (triggerGC && i == GC_AT) {
				System.gc();
			}
			if (doOOB && i == EXIT_AT) {
				/* Bounds check throws ArrayIndexOutOfBoundsException out of the method (CatchEnd). */
				sum += arr[arr.length];
			}
			sum += arr[i];
			Reference.reachabilityFence(obj);
		}
		sink = sum;
	}

	@Test
	public void test_nestedLoopExit() {
		for (int i = 0; i < WARMUP_ITERS; i++) {
			nestedLoopExit(4, i >= GC_START_ITER);
		}
	}

	private static void nestedLoopExit(int outerCount, boolean triggerGC) {
		Object obj = new Object();
		WeakReference<Object> weak = new WeakReference<>(obj);
		int sum = 0;
		int innerLen = LOOP_LEN / outerCount;
		for (int o = 0; o < outerCount; o++) {
			for (int i = 0; i < innerLen; i++) {
				if (triggerGC && o == 0 && i == 100) {
					System.gc();
				}
				sum += i;
				Reference.reachabilityFence(obj);
			}
		}
		sink = sum;
		Assert.assertNotNull(weak.get(), "Object collected before nested loop exit");
	}

	private static final class Holder {
		final Object value = new Object();
	}

	@Test
	public void test_nullableBaseEarlyExit() {
		Holder holder = new Holder();
		for (int i = 0; i < WARMUP_ITERS; i++) {
			int res = loopNullableBaseEarlyExit((i & 127) == 0 ? null : holder);
			if ((i & 127) == 0) {
				Assert.assertEquals(res, -1);
			} else {
				Assert.assertTrue(res > 0);
			}
		}
	}

	private static int loopNullableBaseEarlyExit(Holder holder) {
		int sum = 0;
		for (int i = 0; i < LOOP_LEN; i++) {
			if (holder == null) {
				return -1;
			}
			sum += i;
			Reference.reachabilityFence(holder.value);
		}
		sink = sum;
		return sum;
	}
}
