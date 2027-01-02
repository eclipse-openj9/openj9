/*
 * Copyright IBM Corp. and others 2019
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
 * Assisted-by: OpenAI Codex
 */

package org.openj9.test.attachAPI;

import org.testng.AssertJUnit;

import java.io.IOException;
import java.lang.management.GarbageCollectorMXBean;
import java.lang.management.ManagementFactory;
import java.util.Arrays;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.Optional;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

import org.openj9.test.util.StringUtilities;
import org.testng.annotations.BeforeSuite;
import org.testng.annotations.Test;

@Test(groups = { "level.extended" })
public class TestJstat extends AttachApiTest {

	private static final String JSTAT_COMMAND = "jstat"; //$NON-NLS-1$
	private static final String JSTAT_OPTION_CLASS = "-class"; //$NON-NLS-1$
	private static final String JSTAT_OPTION_GC = "-gc"; //$NON-NLS-1$
	private static final String JSTAT_OPTION_CLASS_HEADER = "Class Loaded    Class Unloaded"; //$NON-NLS-1$
	private static final String HEAP_HEADER = "Heap used (bytes)  Heap committed (bytes)  Heap max (bytes)"; //$NON-NLS-1$
	private static final String GC_HEADER = "Collector                         Collections  Collection time (ms)"; //$NON-NLS-1$
	private static final Pattern GC_ROW = Pattern.compile("^(.+?)\\s+(\\d+|N/A)\\s+(\\d+|N/A)\\s*$"); //$NON-NLS-1$
	Object syncObject = new Object();
	private String vmId;

	@Test
	public void testOptions() throws IOException {
		List<String> jstatOutput = runCommand(Arrays.asList("-options")); //$NON-NLS-1$
		logOutput(jstatOutput, JSTAT_COMMAND);
		AssertJUnit.assertTrue(JSTAT_OPTION_CLASS + " missing", jstatOutput.contains(JSTAT_OPTION_CLASS)); //$NON-NLS-1$
		AssertJUnit.assertTrue(JSTAT_OPTION_GC + " missing", jstatOutput.contains(JSTAT_OPTION_GC)); //$NON-NLS-1$
	}

	@Test
	public void testHelp() throws IOException {
		List<String> output = runCommand(Arrays.asList("-h")); //$NON-NLS-1$
		AssertJUnit.assertTrue("-gc missing from help", StringUtilities.searchSubstring(JSTAT_OPTION_GC, output).isPresent()); //$NON-NLS-1$
	}

	@Test
	public void testGcRequiresVmId() throws IOException {
		List<String> output = runCommand(Arrays.asList(JSTAT_OPTION_GC));
		AssertJUnit.assertTrue("Missing VM ID error", output.contains("A <vmid> is required")); //$NON-NLS-1$ //$NON-NLS-2$
		AssertJUnit.assertFalse("Unexpected GC result", output.contains(HEAP_HEADER)); //$NON-NLS-1$
	}

	@Test
	public void testOptionGc() throws IOException {
		List<GarbageCollectorMXBean> beans = ManagementFactory.getGarbageCollectorMXBeans();
		Map<String, long[]> before = new HashMap<>();
		for (GarbageCollectorMXBean bean : beans) {
			before.put(bean.getName(), new long[] { bean.getCollectionCount(), bean.getCollectionTime() });
		}
		long maxBefore = ManagementFactory.getMemoryMXBean().getHeapMemoryUsage().getMax();
		List<String> output = runCommand(Arrays.asList(JSTAT_OPTION_GC, vmId));
		long maxAfter = ManagementFactory.getMemoryMXBean().getHeapMemoryUsage().getMax();
		Map<String, long[]> after = new HashMap<>();
		for (GarbageCollectorMXBean bean : beans) {
			after.put(bean.getName(), new long[] { bean.getCollectionCount(), bean.getCollectionTime() });
		}
		logOutput(output, JSTAT_COMMAND);

		int heapHeader = output.indexOf(HEAP_HEADER);
		AssertJUnit.assertTrue("Heap header missing", (heapHeader >= 0) && (heapHeader + 1 < output.size())); //$NON-NLS-1$
		String[] heap = output.get(heapHeader + 1).trim().split("\\s+"); //$NON-NLS-1$
		AssertJUnit.assertEquals("Heap field count", 3, heap.length); //$NON-NLS-1$
		long used = Long.parseLong(heap[0]);
		long committed = Long.parseLong(heap[1]);
		AssertJUnit.assertTrue("Invalid heap usage", (used >= 0) && (committed >= used)); //$NON-NLS-1$
		assertValueInRange(heap[2], maxBefore, maxAfter);

		int collectorHeader = output.indexOf(GC_HEADER);
		AssertJUnit.assertTrue("Collector header missing", collectorHeader >= 0); //$NON-NLS-1$
		Map<String, long[]> seen = new HashMap<>();
		for (int i = collectorHeader + 1; i < output.size(); i++) {
			String line = output.get(i).trim();
			if (line.isEmpty()) {
				continue;
			}
			Matcher matcher = GC_ROW.matcher(line);
			AssertJUnit.assertTrue("Invalid collector row: " + line, matcher.matches()); //$NON-NLS-1$
			String name = matcher.group(1).trim();
			AssertJUnit.assertTrue("Unexpected collector: " + name, before.containsKey(name)); //$NON-NLS-1$
			AssertJUnit.assertFalse("Duplicate collector: " + name, seen.containsKey(name)); //$NON-NLS-1$
			long[] start = before.get(name);
			long[] end = after.get(name);
			assertValueInRange(matcher.group(2), start[0], end[0]);
			assertValueInRange(matcher.group(3), start[1], end[1]);
			seen.put(name, start);
		}
		AssertJUnit.assertEquals("Missing collectors", before.keySet(), seen.keySet()); //$NON-NLS-1$
	}

	private static void assertValueInRange(String value, long before, long after) {
		if ((before == -1) && (after == -1)) {
			AssertJUnit.assertEquals("N/A", value); //$NON-NLS-1$
		} else {
			long actual = Long.parseLong(value);
			AssertJUnit.assertTrue("Value outside target range: " + actual, //$NON-NLS-1$
					(actual >= Math.min(before, after)) && (actual <= Math.max(before, after)));
		}
	}

	@Test
	public void testOptionClass() throws IOException {
		List<String> jstatOutput = runCommand(Arrays.asList(JSTAT_OPTION_CLASS, vmId));
		logOutput(jstatOutput, JSTAT_COMMAND);
		Optional<String> searchResult = StringUtilities.searchSubstring(JSTAT_OPTION_CLASS_HEADER, jstatOutput);
		AssertJUnit.assertTrue(JSTAT_OPTION_CLASS_HEADER + " missing", searchResult.isPresent()); //$NON-NLS-1$
	}

	@BeforeSuite
	protected void setupSuite() {
		getJdkUtilityPath(JSTAT_COMMAND);
		AssertJUnit.assertTrue("Attach API failed to launch", TargetManager.waitForAttachApiInitialization()); //$NON-NLS-1$
		vmId = TargetManager.getVmId();
	}
}
