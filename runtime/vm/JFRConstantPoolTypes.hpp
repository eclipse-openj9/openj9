/*******************************************************************************
 * Copyright IBM Corp. and others 2024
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
#if !defined(JFRCONSTANTPOOLTYPES_HPP_)
#define JFRCONSTANTPOOLTYPES_HPP_

#include "j9cfg.h"

#if defined(J9VM_OPT_JFR)

#include "j9hypervisor.h"
#include "j9.h"
#include "omr.h"
#include "omrlinkedlist.h"
#include "vm_api.h"
#include "vm_internal.h"
#include "ut_j9vm.h"
#include "BufferWriter.hpp"
#include "GCExtensions.hpp"
#include "JFRUtils.hpp"
#include "ObjectAccessBarrierAPI.hpp"

#include <cstring>

J9_DECLARE_CONSTANT_UTF8(nullString, "(nullString)");
J9_DECLARE_CONSTANT_UTF8(unknownClass, "(defaultPackage)/(unknownClass)");
J9_DECLARE_CONSTANT_UTF8(nativeMethod, "(nativeMethod)");
J9_DECLARE_CONSTANT_UTF8(nativeMethodSignature, "()");
J9_DECLARE_CONSTANT_UTF8(defaultPackage, "");
J9_DECLARE_CONSTANT_UTF8(bootLoaderName, "boostrapClassLoader");
J9_DECLARE_CONSTANT_UTF8(unknownThread, "unknown thread");

enum JFRStringConstants {
	DefaultString = 0,
	UnknownClass = 1,
	NativeMethod = 2,
	NativeMethodSignature = 3,
};

enum FrameType {
	Interpreted = J9VM_STACK_FRAME_INTERPRETER,
	JIT = J9VM_STACK_FRAME_JIT,
	JIT_Inline = J9VM_STACK_FRAME_JIT_INLINE,
	Native = J9VM_STACK_FRAME_NATIVE,
	FrameTypeCount,
};

enum OOPModeType {
	ZeroBased = 0,
	OOPModeTypeCount,
};

enum GCNameType {
	Default = 0,
	Global,
	Scavenge,
	PartialGarbageCollect,
	GlobalMarkPhase,
	GlobalGarbageCollect,
	Epsilon,
	GCNameTypeCount,
};

enum GCCauseType {
	Other = 0,
	SystemGC,
	AllocFailure,
	AllocTaxation,
	ConcurrentKickoff,
	GCCauseTypeCount,
};

enum GCWhenType {
	BeforeGC = 0,
	AfterGC = 1,
	GCWhenTypeCount
};

enum ThreadState {
	NEW = 0,
	TERMINATED,
	RUNNABLE,
	SLEEPING,
	WAITING,
	TIMED_WAITING,
	PARKED,
	TIMED_PARKED,
	BLOCKED,
	THREADSTATE_COUNT,
};

struct ClassEntry {
	U_32 classID;
	U_32 classLoaderIndex;
	U_32 nameStringUTF8Index;
	U_32 packageIndex;
	I_32 modifiers;
	BOOLEAN hidden;
	U_32 index;
	J9Class *shallow;
	ClassEntry *next;
};

struct PackageEntry {
	UDATA romClass;
	U_32 moduleIndex;
	BOOLEAN exported;
	U_32 packageNameLength;
	const U_8 *packageName;
	U_32 index;
	U_32 symbolTableEntry;
	PackageEntry *next;
};

struct ModuleEntry {
	U_32 moduleID;
	U_32 nameStringIndex;
	U_32 versionStringIndex;
	U_32 locationStringUTF8Index;
	U_32 classLoaderIndex;
	U_32 index;
	ModuleEntry *next;
};

struct ClassloaderEntry {
	U_32 classLoaderID;
	U_32 classIndex;
	U_32 nameIndex;
	U_32 index;
	ClassloaderEntry *next;
};

struct MethodEntry {
	UDATA methodID;
	U_32 classIndex;
	U_32 nameStringUTF8Index;
	U_32 descriptorStringUTF8Index;
	U_32 modifiers;
	BOOLEAN hidden;
	U_32 index;
	MethodEntry *next;
};

struct StringUTF8Entry {
	J9UTF8 *string;
	BOOLEAN free;
	U_32 index;
};

struct ThreadEntry {
	U_64 index;
	I_64 osTID;
	I_64 javaTID;
	J9UTF8 *javaThreadName;
	J9UTF8 *osThreadName;
	U_32 threadGroupIndex;
	ThreadEntry *next;
	BOOLEAN freeName;
};

struct ThreadGroupEntry {
	U_32 index;
	U_32 parentIndex;
	J9UTF8* name;
	ThreadGroupEntry *next;
};

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable: 4200) /* Suppress warning about use of flexible array. */
#endif /* defined(_MSC_VER) */

struct NetworkInterfaceNameEntry {
	NetworkInterfaceNameEntry *next;
	U_32 index;
	char networkInterfaceName[0];
};

#if defined(_MSC_VER)
#pragma warning(pop)
#endif /* defined(_MSC_VER) */

struct StackFrame {
	U_32 methodIndex;
	I_32 lineNumber;
	I_32 bytecodeIndex;
	FrameType frameType;
};

struct ExecutionSampleEntry {
	I_64 ticks;
	ThreadState state;
	U_32 stackTraceIndex;
	U_64 threadIndex;
};

struct ThreadStartEntry {
	I_64 ticks;
	U_32 stackTraceIndex;
	U_64 threadIndex;
	U_64 eventThreadIndex;
	U_64 parentThreadIndex;
};

struct ThreadEndEntry {
	I_64 ticks;
	U_64 threadIndex;
	U_64 eventThreadIndex;
};

struct ThreadSleepEntry {
	I_64 ticks;
	I_64 duration;
	I_64 sleepTime;
	U_64 threadIndex;
	U_64 eventThreadIndex;
	U_32 stackTraceIndex;
};

struct MonitorWaitEntry {
	I_64 ticks;
	I_64 duration;
	I_64 timeOut;
	I_64 monitorAddress;
	U_32 monitorClass;
	U_64 notifierThread;
	U_64 threadIndex;
	U_64 eventThreadIndex;
	U_32 stackTraceIndex;
	BOOLEAN timedOut;
};

struct MonitorEnterEntry {
	I_64 ticks;
	I_64 duration;
	I_64 monitorAddress;
	U_32 monitorClass;
	I_64 previousOwnerThread;
	U_64 threadIndex;
	U_64 eventThreadIndex;
	U_32 stackTraceIndex;
};

struct ThreadParkEntry {
	I_64 ticks;
	I_64 duration;
	U_64 threadIndex;
	U_64 eventThreadIndex;
	U_32 stackTraceIndex;
	U_32 parkedClass;
	I_64 timeOut;
	I_64 untilTime;
	U_64 parkedAddress;
};

struct StackTraceEntry {
	U_64 currentThreadID;
	U_64 vmThread;
	I_64 ticks;
	U_32 numOfFrames;
	U_32 index;
	StackFrame *frames;
	BOOLEAN truncated;
	StackTraceEntry *next;
};

struct CPULoadEntry {
	I_64 ticks;
	float jvmUser;
	float jvmSystem;
	float machineTotal;
};

struct ThreadCPULoadEntry {
	I_64 ticks;
	U_64 threadIndex;
	float userCPULoad;
	float systemCPULoad;
};

struct ClassLoadingStatisticsEntry {
	I_64 ticks;
	I_64 loadedClassCount;
	I_64 unloadedClassCount;
};

struct ClassLoaderStatisticsEntry {
	I_64 ticks;
	U_32 classLoaderIndex;
	U_32 parentClassLoaderIndex;
	U_64 classLoaderData;
	I_64 classCount;
	U_64 chunkSize;
	I_64 blockSize;
	I_64 hiddenClassCount;
	U_64 hiddenChunkSize;
	U_64 hiddenBlockSize;
};

struct ThreadAllocationStatisticsEntry {
	I_64 ticks;
	U_64 threadIndex;
	U_64 allocated;
};

struct ThreadContextSwitchRateEntry {
	I_64 ticks;
	float switchRate;
};

struct ThreadStatisticsEntry {
	I_64 ticks;
	U_64 activeThreadCount;
	U_64 daemonThreadCount;
	U_64 accumulatedThreadCount;
	U_64 peakThreadCount;
};

struct SystemGCEntry {
	I_64 ticks;
	I_64 duration;
	U_64 eventThreadIndex;
	U_32 stackTraceIndex;
};

struct OldGarbageCollectionEntry {
	I_64 ticks;
	I_64 duration;
	UDATA gcID;
};

struct YoungGarbageCollectionEntry {
	I_64 ticks;
	I_64 duration;
	UDATA gcID;
	UDATA tenureThreshold;
};

struct GarbageCollectionEntry {
	I_64 ticks;
	I_64 duration;
	UDATA gcID;
	GCNameType gcNameID;
	GCCauseType gcCauseID;
	U_64 sumOfPauses;
	U_64 longestPause;
};

struct VirtualSpaceEntry {
	U_64 start;
	U_64 committedEnd;
	U_64 committedSize;
	U_64 reservedEnd;
	U_64 reservedSize;
};

struct GCHeapSummaryEntry {
	I_64 ticks;
	UDATA gcID;
	U_32 gcWhenID;
	VirtualSpaceEntry heapSpace;
	I_64 heapUsed;
};

struct NetworkUtilizationEntry {
	I_64 ticks;
	U_32 networkInterfaceIndex;
	I_64 readRate;
	I_64 writeRate;
};

struct ModuleRequireEntry {
	I_64 ticks;
	U_32 sourceModuleIndex;
	U_32 requiredModuleIndex;
};

struct ModuleExportEntry {
	I_64 ticks;
	U_32 exportedPackageIndex;
	U_32 targetModuleIndex;
};

struct JVMInformationEntry {
	const char *jvmName;
	const char *jvmVersion;
	char *jvmArguments;
	const char *jvmFlags;
	const char *javaArguments;
	I_64 jvmStartTime;
	I_64 pid;
};

struct SystemProcessEntry {
	I_64 ticks;
	UDATA pid;
	char *commandLine;
};

struct CPUInformationEntry {
	const char *cpu;
	char *description;
	U_32 sockets;
	U_32 cores;
	U_32 hwThreads;
};

struct GCHeapConfigurationEntry {
	U_64 minSize;
	U_64 maxSize;
	U_64 initialSize;
	BOOLEAN usesCompressedOops;
	OOPModeType compressedOopsMode;
	U_64 objectAlignment;
	UDATA heapAddressBits;
};

struct YoungGenerationConfigurationEntry {
	U_64 minSize;
	U_64 maxSize;
	U_64 newRatio;
};

struct GCConfigurationEntry {
	GCNameType youngCollector;
	GCNameType oldCollector;
	U_32 parallelGCThreads;
	U_32 concurrentGCThreads;
	BOOLEAN usesDynamicGCThreads;
	BOOLEAN isExplicitGCConcurrent;
	BOOLEAN isExplicitGCDisabled;
	I_64 pauseTarget;
	U_32 gcTimeRatio;
};

struct GCSurvivorConfigurationEntry {
	U_8 maxTenuringThreshold;
	U_8 initialTenuringThreshold;
};

struct GCTLABConfigurationEntry {
	BOOLEAN usesTLABs;
	U_64 minTLABSize;
	U_64 tlabRefillWasteLimit;
};

struct VirtualizationInformationEntry {
	const char *name;
};

struct OSInformationEntry {
	char *osVersion;
};

struct NativeLibraryEntry {
	I_64 ticks;
	char *name;
	UDATA addressLow;
	UDATA addressHigh;
	NativeLibraryEntry *next;
};

struct DataLossEntry {
	I_64 ticks;
	U_64 amount;
	U_64 total;
};

struct ThreadDumpEntry {
	I_64 ticks;
	U_8 *result;
	UDATA resultLength;
};

struct JavaEventDataEntry {
	UDATA size;
	U_8 *data;
};

struct PhysicalMemoryEntry {
	I_64 ticks;
	U_64 totalSize;
	U_64 usedSize;
};

struct ObjectAllocationSampleEntry {
	I_64 ticks;
	U_64 eventThreadIndex;
	U_32 stackTraceIndex;
	U_32 objectClassIndex;
	U_64 weight;
};

struct JFRConstantEvents {
	JVMInformationEntry JVMInfoEntry;
	CPUInformationEntry CPUInfoEntry;
	VirtualizationInformationEntry VirtualizationInfoEntry;
	OSInformationEntry OSInfoEntry;
	GCHeapConfigurationEntry GCHeapConfigEntry;
	YoungGenerationConfigurationEntry YoungGenConfigEntry;
	GCConfigurationEntry GCConfigEntry;
	GCSurvivorConfigurationEntry GCSurvivorConfigEntry;
	GCTLABConfigurationEntry GCTLABConfigEntry;
};

struct FindShallowUserData {
	J9Pool *shallowEntries;
	class VM_JFRConstantPoolTypes *cp;
};

class VM_JFRConstantPoolTypes {
	/* Data members */
private:
	J9VMThread *_currentThread;
	J9JavaVM *_vm;
	JfrBuildResult _buildResult;
	bool _debug;
	J9PortLibrary *privatePortLibrary;
	bool _newChunk;
	bool _jfrV2;

	/* Constantpool types */
	J9HashTable *_classTable;
	J9HashTable *_packageTable;
	J9HashTable *_moduleTable;
	J9HashTable *_classLoaderTable;
	J9HashTable *_methodTable;
	J9HashTable *_stackTraceTable;
	J9HashTable *_stringUTF8Table;
	J9Pool *_threadTable;
	J9HashTable *_threadGroupTable;
	U_32 _classCount;
	U_32 _packageCount;
	U_32 _moduleCount;
	U_32 _classLoaderCount;
	U_32 _methodCount;
	U_32 _stackTraceCount;
	U_32 _stackFrameCount;
	U_32 _stringUTF8Count;
	U_32 _threadCount;
	U_32 _threadGroupCount;
	U_32 _packageNameCount;
	U_32 _networkInterfaceNameCount;

	/* Event Types */
	J9Pool *_executionSampleTable;
	UDATA _executionSampleCount;
	J9Pool *_threadStartTable;
	UDATA _threadStartCount;
	J9Pool *_threadEndTable;
	UDATA _threadEndCount;
	J9Pool *_threadSleepTable;
	UDATA _threadSleepCount;
	J9Pool *_monitorWaitTable;
	UDATA _monitorWaitCount;
	J9Pool *_monitorEnterTable;
	UDATA _monitorEnterCount;
	J9Pool *_threadParkTable;
	UDATA _threadParkCount;
	J9Pool *_cpuLoadTable;
	UDATA _cpuLoadCount;
	J9Pool *_threadCPULoadTable;
	UDATA _threadCPULoadCount;
	J9Pool *_classLoadingStatisticsTable;
	UDATA _classLoadingStatisticsCount;
	J9Pool *_classLoaderStatisticsTable;
	UDATA _classLoaderStatisticsCount;
	J9Pool *_threadContextSwitchRateTable;
	UDATA _threadContextSwitchRateCount;
	J9Pool *_threadStatisticsTable;
	UDATA _threadStatisticsCount;
	J9Pool *_systemProcessTable;
	UDATA _systemProcessCount;
	UDATA _systemProcessStringSizeTotal;
	J9Pool *_nativeLibrariesTable;
	UDATA _nativeLibrariesCount;
	UDATA _nativeLibraryPathSizeTotal;
	J9Pool *_systemGCTable;
	UDATA _systemGCCount;
	J9Pool *_moduleRequireTable;
	UDATA _moduleRequireCount;
	J9Pool *_moduleExportTable;
	UDATA _moduleExportCount;
	J9Pool *_oldGarbageCollectionTable;
	UDATA _oldGarbageCollectionCount;
	J9Pool *_youngGarbageCollectionTable;
	UDATA _youngGarbageCollectionCount;
	J9Pool *_garbageCollectionTable;
	UDATA _garbageCollectionCount;
	J9Pool *_gcHeapSummaryTable;
	UDATA _gcHeapSummaryCount;
	J9Pool *_networkUtilizationTable;
	UDATA _networkUtilizationCount;
	J9Pool *_dataLossTable;
	UDATA _dataLossCount;
	J9Pool *_threadDumpTable;
	UDATA _threadDumpCount;
	J9Pool *_threadAllocationStatisticsTable;
	UDATA _threadAllocationStatisticsCount;
	J9Pool *_physicalMemoryTable;
	UDATA _physicalMemoryCount;
	J9Pool *_javaEventDataTable;
	UDATA _javaEventDataCount;
	J9Pool *_objectAllocationSampleTable;
	UDATA _objectAllocationSampleCount;

	/* Periodic events. */
	bool _shouldWriteJVMInformation;
	bool _shouldWriteCPUInformationEvent;
	bool _shouldWriteVirtualizationInformationEvent;
	bool _shouldWriteOSInformationEvent;
	bool _shouldWriteInitialSystemPropertyEvents;
	bool _shouldWriteInitialEnvironmentVariableEvents;
	bool _shouldWritewriteGCHeapConfigurationEvent;
	bool _shouldWriteYoungGenerationConfigurationEvent;
	bool _shouldWriteGCConfigurationEvent;
	bool _shouldWriteGCTLABConfigurationEvent;
	bool _shouldWriteSystemProcess;
	bool _shouldWriteNativeLibrary;
	bool _shouldWriteModuleRequire;
	bool _shouldWriteModuleExport;
	bool _shouldWriteGCSurvivorConfigurationEvent;

	/* Processing buffers */
	StackFrame *_currentStackFrameBuffer;
	StackTraceEntry *_previousStackTraceEntry;
	StackTraceEntry *_firstStackTraceEntry;
	ThreadEntry *_previousThreadEntry;
	ThreadEntry *_firstThreadEntry;
	ThreadGroupEntry *_previousThreadGroupEntry;
	ThreadGroupEntry *_firstThreadGroupEntry;
	ModuleEntry *_previousModuleEntry;
	ModuleEntry *_firstModuleEntry;
	NetworkInterfaceNameEntry *_previousNetworkInterfaceNameEntry;
	NetworkInterfaceNameEntry *_firstNetworkInterfaceNameEntry;

	MethodEntry *_previousMethodEntry;
	MethodEntry *_firstMethodEntry;
	ClassEntry *_previousClassEntry;
	ClassEntry *_firstClassEntry;
	ClassloaderEntry *_previousClassloaderEntry;
	ClassloaderEntry *_firstClassloaderEntry;
	PackageEntry *_previousPackageEntry;
	PackageEntry *_firstPackageEntry;
	NativeLibraryEntry *_firstNativeLibraryEntry;
	NativeLibraryEntry *_previousNativeLibraryEntry;

	/* default values */
	ThreadGroupEntry _defaultThreadGroup;
	StringUTF8Entry _defaultStringUTF8Entry;
	StringUTF8Entry _unknownClassStringUTF8Entry;
	StringUTF8Entry _nativeMethodStringUTF8Entry;
	StringUTF8Entry _nativeMethodSignatureStringUTF8Entry;
	PackageEntry _defaultPackageEntry;
	ModuleEntry _defaultModuleEntry;
	ClassEntry _defaultClassEntry;
	MethodEntry _defaultMethodEntry;
	StackTraceEntry _defaultStackTraceEntry;

	UDATA _requiredBufferSize;
	U_32 _currentFrameCount;
	void **_globalStringTable;
	U_32 _newStringUTF8Count;
	U_32 _newPackageCount;

protected:

public:
	static constexpr int STRING_BUFFER_LENGTH = 128;

	/* Function members */
private:
	static UDATA classloaderHashFn(void *key, void *userData);

	static UDATA classloaderHashEqualFn(void *tableNode, void *queryNode, void *userData);

	static UDATA methodHashFn(void *key, void *userData);

	static UDATA methodHashEqualFn(void *tableNode, void *queryNode, void *userData);

	static UDATA jfrStringHashFn(void *key, void *userData);

	static UDATA jfrStringHashEqualFn(void *tableNode, void *queryNode, void *userData);

	static UDATA threadHashFn(void *key, void *userData);

	static UDATA threadHashEqualFn(void *tableNode, void *queryNode, void *userData);

	static UDATA jfrClassHashFn(void *key, void *userData);

	static UDATA jfrClassHashEqualFn(void *tableNode, void *queryNode, void *userData);

	static UDATA jfrPackageHashFn(void *key, void *userData);

	static UDATA jfrPackageHashEqualFn(void *tableNode, void *queryNode, void *userData);

	static UDATA jfrStringUTF8HashEqualFn(void *tableNode, void *queryNode, void *userData);

	static UDATA jfrStringUTF8HashFn(void *key, void *userData);

	static UDATA jfrModuleHashEqualFn(void *tableNode, void *queryNode, void *userData);

	static UDATA jfrModuleHashFn(void *key, void *userData);

	static UDATA stackTraceHashEqualFn(void *tableNode, void *queryNode, void *userData);

	static UDATA stackTraceHashFn(void *key, void *userData);

	static UDATA threadGroupHashEqualFn(void *tableNode, void *queryNode, void *userData);

	static UDATA threadGroupHashFn(void *key, void *userData);

	static UDATA walkStringTablePrint(void *entry, void *userData);

	static UDATA walkStringUTF8TablePrint(void *entry, void *userData);

	static UDATA walkClassesTablePrint(void *entry, void *userData);

	static UDATA walkClassLoadersTablePrint(void *entry, void *userData);

	static void walkThreadTablePrint(void *entry, void *userData);

	static void walkThreadStartTablePrint(void *entry, void *userData);

	static void walkThreadParkTablePrint(void *entry, void *userData);

	static UDATA walkThreadGroupTablePrint(void *entry, void *userData);

	static UDATA walkStackTraceTablePrint(void *entry, void *userData);

	static UDATA findShallowEntries(void *entry, void *userData);

	static void fixupShallowEntries(void *anElement, void *userData);

	static UDATA walkMethodTablePrint(void *entry, void *userData);

	static UDATA walkModuleTablePrint(void *entry, void *userData);

	static UDATA walkPackageTablePrint(void *entry, void *userData);

	static UDATA mergeStringEntriesToGlobalTable(void *entry, void *userData);

	static UDATA mergeStringUTF8EntriesToGlobalTable(void *entry, void *userData);

	static UDATA mergePackageEntriesToGlobalTable(void *entry, void *userData);

	static UDATA freeUTF8Strings(void *entry, void *userData);

	static UDATA freeStackStraceEntries(void *entry, void *userData);

	static void freeThreadNameEntries(void *entry, void *userData);

	static UDATA freeThreadGroupNameEntries(void *entry, void *userData);

	void freeNetworkInterfaceNames();

	U_32 getMethodEntry(J9ROMMethod *romMethod, J9Class *ramClass);

	U_32 getClassEntry(J9Class *clazz, bool shallow = true);

	U_32 addPackageEntry(J9Class *clazz);

	U_32 addPackageEntry(J9Module *fromModule, J9Package *package, BOOLEAN exported);

	U_32 addModuleEntry(J9Module *module);

	U_32 addClassLoaderEntry(J9ClassLoader *classLoader, bool shallow = true);

	/*
	 * Adds class to the table but doesn't fill out fields to avoid
	 * circularities.
	 */
	U_32 getShallowClassEntry(J9Class *clazz);

	U_32 addStringEntry(j9object_t string);

	U_32 addStringUTF8Entry(J9UTF8 *string);

	U_32 addStringUTF8Entry(J9UTF8 *string, bool free);

	U_32 addNetworkInterfaceNameEntry(const char *networkInterfaceName);

	U_32 addThreadGroupEntry(j9object_t threadGroup);

	U_32 addStackTraceEntry(U_64 walkThreadID, I_64 ticks, U_32 numOfFrames, U_32 stackTraceID);

	void addAllThreads();

	void printMergedStringTables();

	void copyToPersistentHashTable(J9HashTable *persistentTable, J9HashTable *transientTable);

	bool isResultNotOKay() {
		if (_buildResult != OK) {
			if (_debug) {
				j9tty_printf(PORTLIB, "failure!!!\n");
			}
			return true;
		}
		return false;
	}

	bool isOkay() {
		return _buildResult == OK;
	}

	static UDATA stackTraceCallback(J9VMThread *vmThread, void *userData, UDATA bytecodeOffset, J9ROMClass *romClass, J9ROMMethod *romMethod, J9UTF8 *fileName, UDATA lineNumber, J9ClassLoader *classLoader, J9Class *ramClass, UDATA frameType)
	{
		VM_JFRConstantPoolTypes *cp = (VM_JFRConstantPoolTypes *)userData;
		StackFrame *frame = &cp->_currentStackFrameBuffer[cp->_currentFrameCount];

		if ((NULL == ramClass) || (NULL == romMethod)) {
			goto skipFrame;
		} else {
			frame->methodIndex = cp->getMethodEntry(romMethod, ramClass);
			frame->frameType = (FrameType) frameType;
		}

		if ((UDATA)-1 == bytecodeOffset) {
			frame->bytecodeIndex = 0;
		} else {
			frame->bytecodeIndex = (I_32)bytecodeOffset;
		}

		if ((UDATA)-1 == lineNumber) {
			frame->lineNumber = 0;
		} else {
			frame->lineNumber = (I_32)lineNumber;
		}

		cp->_currentFrameCount++;

skipFrame:
		return J9_STACKWALK_KEEP_ITERATING;
	}

	void mergeStringTables() {
		/* _stringUTF8Count starts at globalStringTableCount (strings and packages share one index space). */
		_newStringUTF8Count = _stringUTF8Count - _vm->jfrState.checkpointEventTables.globalStringTableCount;
		_newPackageCount = _packageCount - _vm->jfrState.checkpointEventTables.packageCount;
		void **oldGlobalStringTable = _vm->jfrState.checkpointEventTables.globalStringTable;
		U_32 oldGlobalStringTableCount = _vm->jfrState.checkpointEventTables.globalStringTableCount;

		U_32 newTableCount = _vm->jfrState.checkpointEventTables.globalStringTableCount + _newStringUTF8Count + _newPackageCount;
		_globalStringTable = (void **)j9mem_allocate_memory(sizeof(void *) * newTableCount, J9MEM_CATEGORY_JFR);
		if (NULL == _globalStringTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		if (NULL != oldGlobalStringTable) {
			memcpy(_globalStringTable, oldGlobalStringTable, sizeof(void *) * oldGlobalStringTableCount);
		}
		/* Slots 0-4 must always point at this object's default entries; any pointers
		 * inherited from a previous (now destroyed) object are dangling.
		 */
		_globalStringTable[0] = &_defaultStringUTF8Entry;
		_globalStringTable[1] = &_unknownClassStringUTF8Entry;
		_globalStringTable[2] = &_nativeMethodStringUTF8Entry;
		_globalStringTable[3] = &_nativeMethodSignatureStringUTF8Entry;
		_globalStringTable[4] = &_defaultPackageEntry;

		hashTableForEachDo(_stringUTF8Table, &mergeStringUTF8EntriesToGlobalTable, this);
		hashTableForEachDo(_packageTable, &mergePackageEntriesToGlobalTable, this);

		if (_debug) {
			printMergedStringTables();
		}
		j9mem_free_memory(oldGlobalStringTable);
done:
		return;
	}

	/**
	* Helper to get the value of a system property.
	*
	* @param vm[in] the J9JavaVM
	* @param propName[in] the system property name
	*/
	static const char *getSystemProp(J9JavaVM *vm, const char *propName)
	{
		J9VMSystemProperty *jvmInfoProperty = NULL;
		const char *value = "";
		UDATA getPropertyResult = vm->internalVMFunctions->getSystemProperty(vm, propName, &jvmInfoProperty);
		if (J9SYSPROP_ERROR_NONE == getPropertyResult) {
			value = jvmInfoProperty->value;
		}
		return value;
	}

	void addUnknownThreadEntry() {
		ThreadEntry *unknownThreadEntry = (ThreadEntry *)pool_newElement(_threadTable);
		if (NULL == unknownThreadEntry) {
			_buildResult = OutOfMemory;
		} else {
			unknownThreadEntry->index = 0;
			unknownThreadEntry->osTID = (U_64)I_64_MAX;
			unknownThreadEntry->javaTID = (U_64)I_64_MAX;
			unknownThreadEntry->javaThreadName = (J9UTF8 *)&unknownThread;
			unknownThreadEntry->osThreadName = (J9UTF8 *)&unknownThread;
			unknownThreadEntry->threadGroupIndex = 0;
			unknownThreadEntry->freeName = FALSE;

			_firstThreadEntry = unknownThreadEntry;
			_previousThreadEntry = unknownThreadEntry;
		}
	}

protected:

public:

	void addExecutionSampleEntry(J9JFRExecutionSample *executionSampleData);

	void addThreadStartEntry(J9JFRThreadStart *threadStartData);

	void addThreadEndEntry(J9JFREvent *threadEndData);

	void addThreadSleepEntry(J9JFRThreadSlept *threadSleepData);

	void addMonitorWaitEntry(J9JFRMonitorWaited *threadWaitData);

	void addMonitorEnterEntry(J9JFRMonitorEntered *monitorEnterData);

	void addThreadParkEntry(J9JFRThreadParked *threadParkData);

	void addCPULoadEntry(J9JFRCPULoad *cpuLoadData);

	void addThreadCPULoadEntry(J9JFRThreadCPULoad *threadCPULoadData);

	void addClassLoadingStatisticsEntry(J9JFRClassLoadingStatistics *classLoadingStatisticsData);

	void addThreadContextSwitchRateEntry(J9JFRThreadContextSwitchRate *threadContextSwitchRateData);

	void addThreadStatisticsEntry(J9JFRThreadStatistics *threadStatisticsData);

	void addSystemGCEntry(J9JFRSystemGC *systemGCData);

	void addOldGarbageCollectionEntry(J9JFROldGarbageCollection *oldGarbageCollectionData);

	void addYoungGarbageCollectionEntry(J9JFRYoungGarbageCollection *youngGarbageCollectionData);

	void addGarbageCollectionEntry(J9JFRGarbageCollection *garbageCollectionData);

	void addGCHeapSummaryEntry(J9JFRGCHeapSummary *gcHeapSummaryData);

	void addNetworkUtilizationEntry(J9JFRNetworkUtilization *networkUtilizationData);

	void addPhysicalMemoryEntry(J9JFRPhysicalMemory *physicalMemoryData);

	void addDataLossEntry(J9JFRDataLoss *dataLossData);

	void addThreadDumpEntry(J9JFRThreadDump *threadDumpData);

	void addThreadAllocationStatistics(J9JFRThreadAllocationStatistics *threadAlocationData);

	void addThreadObjectEntry(J9JFRThreadObject *tableEntry);

	void addJavaEventDataEntry(J9JFRJavaEventData *event);

	void addObjectAllocationSampleEntry(J9JFRObjectAllocationSample *objectAllocationSampleData);

	void addClassLoaderStatisticsEntry(J9JFRClassLoaderStatistics *classLoaderStatisticsData);

	J9Pool *getExecutionSampleTable()
	{
		return _executionSampleTable;
	}

	J9Pool *getThreadStartTable()
	{
		return _threadStartTable;
	}

	J9Pool *getThreadEndTable()
	{
		return _threadEndTable;
	}

	J9Pool *getThreadSleepTable()
	{
		return _threadSleepTable;
	}

	J9Pool *getMonitorWaitTable()
	{
		return _monitorWaitTable;
	}

	J9Pool *getMonitorEnterTable()
	{
		return _monitorEnterTable;
	}

	J9Pool *getThreadParkTable()
	{
		return _threadParkTable;
	}

	J9Pool *getCPULoadTable()
	{
		return _cpuLoadTable;
	}

	J9Pool *getThreadCPULoadTable()
	{
		return _threadCPULoadTable;
	}

	J9Pool *getClassLoadingStatisticsTable()
	{
		return _classLoadingStatisticsTable;
	}

	J9Pool *getClassLoaderStatisticsTable()
	{
		return _classLoaderStatisticsTable;
	}

	J9Pool *getThreadAllocationStatisticsTable()
	{
		return _threadAllocationStatisticsTable;
	}

	J9Pool *getThreadContextSwitchRateTable()
	{
		return _threadContextSwitchRateTable;
	}

	J9Pool *getThreadStatisticsTable()
	{
		return _threadStatisticsTable;
	}

	J9Pool *getSystemProcessTable()
	{
		return _systemProcessTable;
	}

	J9Pool *getNativeLibraryTable()
	{
		return _nativeLibrariesTable;
	}

	UDATA getExecutionSampleCount()
	{
		return _executionSampleCount;
	}

	J9Pool *getSystemGCTable()
	{
		return _systemGCTable;
	}

	J9Pool *getModuleRequireTable()
	{
		return _moduleRequireTable;
	}

	J9Pool *getModuleExportTable()
	{
		return _moduleExportTable;
	}

	UDATA getsystemGCCount()
	{
		return _systemGCCount;
	}

	J9Pool *getOldGarbageCollectionTable()
	{
		return _oldGarbageCollectionTable;
	}

	UDATA getOldGarbageCollectionCount()
	{
		return _oldGarbageCollectionCount;
	}

	J9Pool *getYoungGarbageCollectionTable()
	{
		return _youngGarbageCollectionTable;
	}

	UDATA getYoungGarbageCollectionCount()
	{
		return _youngGarbageCollectionCount;
	}

	J9Pool *getGarbageCollectionTable()
	{
		return _garbageCollectionTable;
	}

	UDATA getGarbageCollectionCount()
	{
		return _garbageCollectionCount;
	}

	J9Pool *getGCHeapSummaryTable()
	{
		return _gcHeapSummaryTable;
	}

	UDATA getGCHeapSummaryCount()
	{
		return _gcHeapSummaryCount;
	}

	J9Pool *getNetworkUtilizationTable()
	{
		return _networkUtilizationTable;
	}

	UDATA getNetworkUtilizationCount()
	{
		return _networkUtilizationCount;
	}

	J9Pool *getDataLossTable()
	{
		return _dataLossTable;
	}

	UDATA getDataLossCount()
	{
		return _dataLossCount;
	}

	J9Pool *getJavaEventDataTable()
	{
		return _javaEventDataTable;
	}

	UDATA getJavaEventDataCount()
	{
		return _javaEventDataCount;
	}

	J9Pool *getThreadDumpTable()
	{
		return _threadDumpTable;
	}

	UDATA getThreadDumpCount()
	{
		return _threadDumpCount;
	}

	J9Pool *getObjectAllocationSampleTable()
	{
		return _objectAllocationSampleTable;
	}

	UDATA getObjectAllocationSampleCount()
	{
		return _objectAllocationSampleCount;
	}

	UDATA getThreadStartCount()
	{
		return _threadStartCount;
	}

	UDATA getThreadEndCount()
	{
		return _threadEndCount;
	}

	UDATA getThreadSleepCount()
	{
		return _threadSleepCount;
	}

	UDATA getMonitorWaitCount()
	{
		return _monitorWaitCount;
	}

	UDATA getMonitorEnterCount()
	{
		return _monitorEnterCount;
	}

	UDATA getThreadParkCount()
	{
		return _threadParkCount;
	}

	UDATA getCPULoadCount()
	{
		return _cpuLoadCount;
	}

	UDATA getThreadCPULoadCount()
	{
		return _threadCPULoadCount;
	}

	UDATA getClassLoadingStatisticsCount()
	{
		return _classLoadingStatisticsCount;
	}

	UDATA getClassLoaderStatisticsCount()
	{
		return _classLoaderStatisticsCount;
	}

	UDATA getThreadAllocationStatisticsCount()
	{
		return _threadAllocationStatisticsCount;
	}

	UDATA getThreadContextSwitchRateCount()
	{
		return _threadContextSwitchRateCount;
	}

	UDATA getThreadStatisticsCount()
	{
		return _threadStatisticsCount;
	}

	UDATA getSystemProcessCount()
	{
		return _systemProcessCount;
	}

	UDATA getSystemProcessStringSizeTotal()
	{
		return _systemProcessStringSizeTotal;
	}

	UDATA getNativeLibraryCount()
	{
		return _nativeLibrariesCount;
	}

	UDATA getNativeLibraryPathSizeTotal()
	{
		return _nativeLibraryPathSizeTotal;
	}

	UDATA getModuleRequireCount()
	{
		return _moduleRequireCount;
	}

	UDATA getModuleExportCount()
	{
		return _moduleExportCount;
	}

	ClassloaderEntry *getClassloaderEntry()
	{
		return _firstClassloaderEntry;
	}

	U_32 getClassloaderCount()
	{
		return _classLoaderCount - _vm->jfrState.checkpointEventTables.classLoaderCount;
	}

	ClassEntry *getClassEntry()
	{
		return _firstClassEntry;
	}

	U_32 getClassCount()
	{
		return _classCount - _vm->jfrState.checkpointEventTables.classCount;
	}

	ModuleEntry *getModuleEntry()
	{
		return _firstModuleEntry;
	}

	U_32 getModuleCount()
	{
		return _moduleCount - _vm->jfrState.checkpointEventTables.moduleCount;
	}

	MethodEntry *getMethodEntry()
	{
		return _firstMethodEntry;
	}

	U_32 getMethodCount()
	{
		return _methodCount - _vm->jfrState.checkpointEventTables.methodCount;
	}

	void *getSymbolTableEntry(UDATA index)
	{
		return _globalStringTable[index];
	}

	U_32 getSymbolTableCount()
	{
		return _newStringUTF8Count + _newPackageCount;
	}

	U_32 getStringUTF8Count()
	{
		return _newStringUTF8Count;
	}

	PackageEntry *getPackageEntry()
	{
		return _firstPackageEntry;
	}

	U_32 getPackageCount()
	{
		return _newPackageCount;
	}

	UDATA getRequiredBufferSize()
	{
		return _requiredBufferSize;
	}

	U_32 getThreadGroupCount()
	{
		return _threadGroupCount - _vm->jfrState.checkpointEventTables.threadGroupCount;
	}

	ThreadGroupEntry *getThreadGroupEntry()
	{
		return _firstThreadGroupEntry;
	}

	U_32 getThreadCount()
	{
		return _threadCount;
	}

	U_32 getNetworkInterfaceNameCount()
	{
		return _networkInterfaceNameCount;
	}

	NetworkInterfaceNameEntry *getNetworkInterfaceNameEntry()
	{
		return _firstNetworkInterfaceNameEntry;
	}

	ThreadEntry *getThreadEntry()
	{
		return _firstThreadEntry;
	}

	U_32 getStackTraceCount()
	{
		return _stackTraceCount - _vm->jfrState.checkpointEventTables.stackTraceCount;
	}

	StackTraceEntry *getStackTraceEntry()
	{
		return _firstStackTraceEntry;
	}

	U_32 getStackFrameCount()
	{
		return _stackFrameCount;
	}

	UDATA getPhysicalMemoryCount()
	{
		return _physicalMemoryCount;
	}

	J9Pool *getPhysicalMemoryTable()
	{
		return _physicalMemoryTable;
	}

	bool shouldWriteJVMInformation()
	{
		return _shouldWriteJVMInformation;
	}

	bool shouldWriteCPUInformationEvent()
	{
		return _shouldWriteCPUInformationEvent;
	}

	bool shouldWriteVirtualizationInformationEvent()
	{
		return _shouldWriteVirtualizationInformationEvent;
	}

	bool shouldWriteOSInformationEvent()
	{
		return _shouldWriteOSInformationEvent;
	}

	bool shouldWriteInitialSystemPropertyEvents()
	{
		return _shouldWriteInitialSystemPropertyEvents;
	}

	bool shouldWriteInitialEnvironmentVariableEvents()
	{
		return _shouldWriteInitialEnvironmentVariableEvents;
	}

	bool shouldWriteGCHeapConfigurationEvent()
	{
		return _shouldWritewriteGCHeapConfigurationEvent;
	}

	bool shouldWriteYoungGenerationConfigurationEvent()
	{
		return _shouldWriteYoungGenerationConfigurationEvent;
	}

	bool shouldWriteGCConfigurationEvent()
	{
		return _shouldWriteGCConfigurationEvent;
	}

	bool shouldWriteGCSurvivorConfigurationEvent()
	{
		return _shouldWriteGCSurvivorConfigurationEvent;
	}
	bool shouldWriteGCTLABConfigurationEvent()
	{
		return _shouldWriteGCTLABConfigurationEvent;
	}

	bool shouldWriteSystemProcess()
	{
		return _shouldWriteSystemProcess;
	}

	bool shouldWriteNativeLibrary()
	{
		return _shouldWriteNativeLibrary;
	}

	bool shouldWriteModuleRequire()
	{
		return _shouldWriteModuleRequire;
	}

	bool shouldWriteModuleExport()
	{
		return _shouldWriteModuleExport;
	}

	/**
	* Helper to get JFR constantEvents field.
	*
	* @param vm[in] the J9JavaVM
	*/
	static JFRConstantEvents *getJFRConstantEvents(J9JavaVM *vm)
	{
		return (JFRConstantEvents *)vm->jfrState.constantEvents;
	}

	void printTables();

	JfrBuildResult getBuildResult()
	{
		return _buildResult;
	}

	void loadEvents()
	{
		J9JFRBufferWalkState walkstate = {0};
		J9Pool *shallowEntries = NULL;
		J9JFREvent *event = jfrBufferStartDo(&_vm->jfrBuffer, &walkstate);

		while (NULL != event) {
			switch (event->eventType) {
			case J9JFR_EVENT_TYPE_EXECUTION_SAMPLE:
				addExecutionSampleEntry((J9JFRExecutionSample *)event);
				break;
			case J9JFR_EVENT_TYPE_THREAD_START:
				addThreadStartEntry((J9JFRThreadStart *)event);
				break;
			case J9JFR_EVENT_TYPE_THREAD_END:
				addThreadEndEntry((J9JFREvent *)event);
				break;
			case J9JFR_EVENT_TYPE_THREAD_SLEEP:
				addThreadSleepEntry((J9JFRThreadSlept *)event);
				break;
			case J9JFR_EVENT_TYPE_OBJECT_WAIT:
				addMonitorWaitEntry((J9JFRMonitorWaited *)event);
				break;
			case J9JFR_EVENT_TYPE_MONITOR_ENTER:
				addMonitorEnterEntry((J9JFRMonitorEntered *)event);
				break;
			case J9JFR_EVENT_TYPE_THREAD_PARK:
				addThreadParkEntry((J9JFRThreadParked *)event);
				break;
			case J9JFR_EVENT_TYPE_CPU_LOAD:
				addCPULoadEntry((J9JFRCPULoad *)event);
				break;
			case J9JFR_EVENT_TYPE_THREAD_CPU_LOAD:
				addThreadCPULoadEntry((J9JFRThreadCPULoad *)event);
				break;
			case J9JFR_EVENT_TYPE_CLASS_LOADING_STATISTICS:
				addClassLoadingStatisticsEntry((J9JFRClassLoadingStatistics *)event);
				break;
			case J9JFR_EVENT_TYPE_THREAD_CONTEXT_SWITCH_RATE:
				addThreadContextSwitchRateEntry((J9JFRThreadContextSwitchRate *)event);
				break;
			case J9JFR_EVENT_TYPE_THREAD_STATISTICS:
				addThreadStatisticsEntry((J9JFRThreadStatistics *)event);
				break;
			case J9JFR_EVENT_TYPE_SYSTEM_GC:
				addSystemGCEntry((J9JFRSystemGC *)event);
				break;
			case J9JFR_EVENT_TYPE_OLD_GC_ENTRY:
				addOldGarbageCollectionEntry((J9JFROldGarbageCollection *)event);
				break;
			case J9JFR_EVENT_TYPE_YOUNG_GC_ENTRY:
				addYoungGarbageCollectionEntry((J9JFRYoungGarbageCollection *)event);
				break;
			case J9JFR_EVENT_TYPE_GARBAGE_COLLECTION_ENTRY:
				addGarbageCollectionEntry((J9JFRGarbageCollection *)event);
				break;
			case J9JFR_EVENT_TYPE_GC_HEAP_SUMMARY_ENTRY:
				addGCHeapSummaryEntry((J9JFRGCHeapSummary *)event);
				break;
			case J9JFR_EVENT_TYPE_NETWORKUTILIZATION:
				addNetworkUtilizationEntry((J9JFRNetworkUtilization *)event);
				break;
			case J9JFR_EVENT_TYPE_JVM_INFORMATION:
				_shouldWriteJVMInformation = true;
				break;
			case J9JFR_EVENT_TYPE_CPU_INFORMATION:
				_shouldWriteCPUInformationEvent = true;
				break;
			case J9JFR_EVENT_TYPE_VIRTUALIZATION_INFORMATION:
				_shouldWriteVirtualizationInformationEvent = true;
				break;
			case J9JFR_EVENT_TYPE_OS_INFORMATION:
				_shouldWriteOSInformationEvent = true;
				break;
			case J9JFR_EVENT_TYPE_INITIAL_SYSTEM_PROPERTY:
				_shouldWriteInitialSystemPropertyEvents = true;
				break;
			case J9JFR_EVENT_TYPE_INITIAL_ENVIRONMENT_VARIABLE:
				_shouldWriteInitialEnvironmentVariableEvents = true;
				break;
			case J9JFR_EVENT_TYPE_GC_HEAP_CONFIGURATION:
				_shouldWritewriteGCHeapConfigurationEvent = true;
				break;
			case J9JFR_EVENT_TYPE_YOUNG_GENERATION_CONFIGURATION:
				_shouldWriteYoungGenerationConfigurationEvent = true;
				break;
			case J9JFR_EVENT_TYPE_GC_CONFIGURATION:
				_shouldWriteGCConfigurationEvent = true;
				break;
			case J9JFR_EVENT_TYPE_PHYSICAL_MEMORY:
				addPhysicalMemoryEntry((J9JFRPhysicalMemory *)event);
				break;
			case J9JFR_EVENT_TYPE_SYSTEM_PROCESS:
				_shouldWriteSystemProcess = true;
				break;
			case J9JFR_EVENT_TYPE_NATIVE_LIBRARY:
				_shouldWriteNativeLibrary = true;
				break;
			case J9JFR_EVENT_TYPE_MODULE_REQUIRE:
				_shouldWriteModuleRequire = true;
				break;
			case J9JFR_EVENT_TYPE_MODULE_EXPORT:
				_shouldWriteModuleExport = true;
				break;
			case J9JFR_EVENT_TYPE_CLASS_LOADER_STATISTICS:
				addClassLoaderStatisticsEntry((J9JFRClassLoaderStatistics *)event);
				break;
			case J9JFR_EVENT_TYPE_THREAD_DUMP:
				addThreadDumpEntry((J9JFRThreadDump *)event);
				break;
			case J9JFR_EVENT_TYPE_DATA_LOSS:
				addDataLossEntry((J9JFRDataLoss *)event);
				break;
			case J9JFR_EVENT_TYPE_THREAD_ALLOCATION_STATISTICS:
				addThreadAllocationStatistics((J9JFRThreadAllocationStatistics *)event);
				break;
			case J9JFR_EVENT_TYPE_GC_SURVIVOR_CONFIGURATION:
				_shouldWriteGCSurvivorConfigurationEvent = true;
				break;
			case J9JFR_EVENT_TYPE_GC_TLAB_CONFIGURATION:
				_shouldWriteGCTLABConfigurationEvent = true;
				break;
			case J9JFR_EVENT_TYPE_STACKTRACE:
			{
				J9JFREventWithStackTrace *stackTraceEvent = (J9JFREventWithStackTrace *)event;
				consumeStackTrace(stackTraceEvent->currentThreadTID, J9JFRSTACKTRACEEVENT_STACKTRACE(stackTraceEvent), stackTraceEvent->stackTraceSize, stackTraceEvent->stackTraceID);
				break;
			}
			case J9JFR_EVENT_TYPE_JAVA_EVENT_DATA:
				addJavaEventDataEntry((J9JFRJavaEventData *)event);
				break;
			case J9JFR_EVENT_TYPE_OBJECT_ALLOCATION_SAMPLE:
				addObjectAllocationSampleEntry((J9JFRObjectAllocationSample *)event);
				break;
			case J9JFR_EVENT_TYPE_CLASS_REFERENCE:
				getClassEntry(((J9JFRClassReference *)event)->referencedClass);
				break;
			default:
				Assert_VM_unreachable();
				break;
			}
			event = jfrBufferNextDo(&walkstate);
		}

		if (isResultNotOKay()) {
			goto done;
		}

		if (FALSE == _vm->jfrState.isConstantEventsInitialized) {
			omrthread_monitor_enter(_vm->jfrState.isConstantEventsInitializedMutex);
			if (FALSE == _vm->jfrState.isConstantEventsInitialized) {
				VM_JFRConstantPoolTypes::initializeJFRConstantEvents(_vm, _currentThread, &_buildResult);
				if (isResultNotOKay()) {
					VM_JFRConstantPoolTypes::freeJFRConstantEvents(_vm);
					omrthread_monitor_exit(_vm->jfrState.isConstantEventsInitializedMutex);
					goto done;
				}
				/* Ensure that initialization is complete when the initialized variable is set to true */
				VM_AtomicSupport::writeBarrier();
				_vm->jfrState.isConstantEventsInitialized = TRUE;
			}
			omrthread_monitor_exit(_vm->jfrState.isConstantEventsInitializedMutex);
		}

		if (J9_ARE_NO_BITS_SET(_vm->extendedRuntimeFlags3, J9_EXTENDED_RUNTIME3_JFR_V2_SUPPORT)) {
			loadSystemProcesses(_currentThread);
			loadNativeLibraries(_currentThread);
			loadModuleRequireAndModuleExportEvents();
			loadClassLoaderStatisticsEvents(_currentThread);
			loadThreadDumpEvents(_currentThread);
			loadThreadAllocationStatisticsEvents();
		} else {
			if (_shouldWriteSystemProcess) {
				loadSystemProcesses(_currentThread);
			}
			if (_shouldWriteNativeLibrary) {
				loadNativeLibraries(_currentThread);
			}
			if (_shouldWriteModuleRequire || _shouldWriteModuleExport) {
				loadModuleRequireAndModuleExportEvents();
			}
		}

		addAllThreads();

		shallowEntries = pool_new(sizeof(ClassEntry **), 0, sizeof(U_64), 0, J9_GET_CALLSITE(), OMRMEM_CATEGORY_VM, POOL_FOR_PORT(privatePortLibrary));
		if (NULL == shallowEntries) {
			_buildResult = OutOfMemory;
			goto done;
		}

		{
			/* Fixing up a shallow entry may create new shallow entries, repeat until none are left. */
			const U_32 maxFixupIterations = 1000;
			U_32 iteration = 0;
			FindShallowUserData findShallowData = { shallowEntries, this };
			for (;;) {
				if (isResultNotOKay()) {
					break;
				}
				Assert_VM_true(iteration < maxFixupIterations);
				hashTableForEachDo(_classTable, findShallowEntries, &findShallowData);
				if (isResultNotOKay() || (0 == pool_numElements(shallowEntries))) {
					break;
				}
				pool_do(shallowEntries, fixupShallowEntries, this);
				pool_clear(shallowEntries);
				iteration += 1;
			}
		}

		pool_kill(shallowEntries);

		mergeStringTables();

done:
		return;
	}

	U_32 consumeStackTrace(U_64 walkThreadTID, UDATA *walkStateCache, UDATA numberOfFrames, U_32 stackTraceID) {
		U_32 index = U_32_MAX;
		UDATA expandedStackTraceCount = 0;

		if (0 == numberOfFrames) {
			index = 0;
			goto done;
		}

		expandedStackTraceCount = iterateStackTraceImpl(_currentThread, (j9object_t *)walkStateCache, NULL, NULL, FALSE, FALSE, numberOfFrames, FALSE);

		_currentStackFrameBuffer = (StackFrame *)j9mem_allocate_memory(sizeof(StackFrame) * expandedStackTraceCount, J9MEM_CATEGORY_JFR);
		_currentFrameCount = 0;
		if (NULL == _currentStackFrameBuffer) {
			_buildResult = OutOfMemory;
			goto done;
		}

		iterateStackTraceImpl(_currentThread, (j9object_t *)walkStateCache, &stackTraceCallback, this, FALSE, FALSE, numberOfFrames, FALSE);

		index = addStackTraceEntry(walkThreadTID, j9time_nano_time(), _currentFrameCount, stackTraceID);
		_stackFrameCount += (U_32)expandedStackTraceCount;
		_currentStackFrameBuffer = NULL;

done:
		return index;
	}

	/**
	 * Initialize constantEvents.
	 *
	 * @param vm[in] the J9JavaVM
	 */
	static void initializeJFRConstantEvents(J9JavaVM *vm, J9VMThread *currentThread, JfrBuildResult *result)
	{
		initializeJVMInformationEvent(vm, currentThread, result);
		initializeCPUInformationEvent(vm, currentThread, result);
		initializeVirtualizationInformation(vm);
		initializeOSInformation(vm, result);
		initializeGCHeapConfigurationEvent(vm);
		initializeYoungGenerationConfigurationEvent(vm);
		initializeGCConfigurationEvent(vm);
		initializeGCSurvivorConfigurationEvent(vm);
		initializeGCTLABConfigurationEvent(vm);
	}

	/**
	 * Free constantEvents.
	 *
	 * @param vm[in] the J9JavaVM
	 */
	static void freeJFRConstantEvents(J9JavaVM *vm)
	{
		PORT_ACCESS_FROM_JAVAVM(vm);

		freeJVMInformationEvent(vm);
		freeCPUInformationEvent(vm);
		freeOSInformation(vm);

		j9mem_free_memory(vm->jfrState.constantEvents);
	}

	/**
	 * Initialize JVMInformationEntry.
	 *
	 * @param vm[in] the J9JavaVM
	 */
	static void initializeJVMInformationEvent(J9JavaVM *vm, J9VMThread *currentThread, JfrBuildResult *result)
	{
		PORT_ACCESS_FROM_JAVAVM(vm);
		/* Initialize JVM Information */
		JVMInformationEntry *jvmInformation = &(getJFRConstantEvents(vm)->JVMInfoEntry);

		/* Set JVM name */
		jvmInformation->jvmName = getSystemProp(vm, "java.vm.name");

		/* Set JVM version */
		jvmInformation->jvmVersion = getSystemProp(vm, "java.vm.info");

		/* Set Java arguments */
		jvmInformation->javaArguments = getSystemProp(vm, "sun.java.command");

		/* Set JVM arguments by concatenating actualVMArgs */
		JavaVMInitArgs *vmArgs = vm->vmArgsArray->actualVMArgs;
		UDATA vmArgsLen = vmArgs->nOptions;
		for (IDATA i = 0; i < vmArgs->nOptions; i++) {
			vmArgsLen += strlen(vmArgs->options[i].optionString);
		}

		jvmInformation->jvmArguments = (char *)j9mem_allocate_memory(vmArgsLen, J9MEM_CATEGORY_JFR);
		char *cursor = jvmInformation->jvmArguments;

		if (NULL != cursor) {
			for (IDATA i = 0; i < vmArgs->nOptions; i++) {
				UDATA len = strlen(vmArgs->options[i].optionString);
				memcpy(cursor, vmArgs->options[i].optionString, len);
				cursor += len;

				if (i == (vmArgs->nOptions - 1)) {
					*cursor = '\0';
				} else {
					*cursor = ' ';
				}
				cursor += 1;
			}
		} else {
			*result = OutOfMemory;
		}
		/* Ignoring jvmFlags for now */
		jvmInformation->jvmFlags = NULL;
		jvmInformation->jvmStartTime = vm->j9ras->startTimeMillis;
		jvmInformation->pid = vm->j9ras->pid;
	}

	/**
	 * Free JVMInfoEntry.
	 *
	 * @param vm[in] the J9JavaVM
	 */
	static void freeJVMInformationEvent(J9JavaVM *vm)
	{
		JFRConstantEvents *jfrConstantEvents = getJFRConstantEvents(vm);
		if (NULL != jfrConstantEvents) {
			PORT_ACCESS_FROM_JAVAVM(vm);
			j9mem_free_memory(jfrConstantEvents->JVMInfoEntry.jvmArguments);
			jfrConstantEvents->JVMInfoEntry.jvmArguments = NULL;
		}
	}

	/**
	 * Initialize CPUInformationEntry.
	 *
	 * @param vm[in] the J9JavaVM
	 */
	static void initializeCPUInformationEvent(J9JavaVM *vm, J9VMThread *currentThread, JfrBuildResult *result)
	{
		PORT_ACCESS_FROM_JAVAVM(vm);
		OMRPORT_ACCESS_FROM_J9PORT(privatePortLibrary);

		CPUInformationEntry *cpuInformation = &(getJFRConstantEvents(vm)->CPUInfoEntry);

		/* Set CPU type */
		cpuInformation->cpu = j9sysinfo_get_CPU_architecture();

		/* Set CPU description */
		OMRProcessorDesc desc = {};
		omrsysinfo_get_processor_description(&desc);
		char buffer[2048];
		omrsysinfo_get_processor_feature_string(&desc, buffer, sizeof(buffer));
		UDATA len = strlen(buffer) + 1;
		cpuInformation->description = (char *)j9mem_allocate_memory(len, J9MEM_CATEGORY_JFR);
		if (NULL != cpuInformation->description) {
			memcpy(cpuInformation->description, buffer, len);
		} else {
			*result = OutOfMemory;
		}

		cpuInformation->cores = (U_32)j9sysinfo_get_number_CPUs_by_type(J9PORT_CPU_PHYSICAL);
		/* Setting number of sockets to number of cores for now as there's no easy way to get this info.
		 * TODO: fix this when we can query number of sockets from OMR
		 */
		cpuInformation->sockets = cpuInformation->cores;
		cpuInformation->hwThreads = (U_32)j9sysinfo_get_number_CPUs_by_type(J9PORT_CPU_TARGET);
	}

	/**
	 * Free CPUInfoEntry.
	 *
	 * @param vm[in] the J9JavaVM
	 */
	static void freeCPUInformationEvent(J9JavaVM *vm)
	{
		JFRConstantEvents *jfrConstantEvents = getJFRConstantEvents(vm);
		if (NULL != jfrConstantEvents) {
			PORT_ACCESS_FROM_JAVAVM(vm);
			j9mem_free_memory(jfrConstantEvents->CPUInfoEntry.description);
			jfrConstantEvents->CPUInfoEntry.description = NULL;
		}
	}

	/**
	 * Initialize VirtualizationInformationEntry.
	 *
	 * @param vm[in] the J9JavaVM
	 */
	static void initializeVirtualizationInformation(J9JavaVM *vm)
	{
		PORT_ACCESS_FROM_JAVAVM(vm);

		VirtualizationInformationEntry *virtualizationInfo = &(getJFRConstantEvents(vm)->VirtualizationInfoEntry);

		intptr_t rc = j9hypervisor_hypervisor_present();
		J9HypervisorVendorDetails vendorDetails = {0};

		switch (rc) {
		case J9HYPERVISOR_NOT_PRESENT:
			virtualizationInfo->name = "No virtualization detected";
			break;
		case J9PORT_ERROR_HYPERVISOR_UNSUPPORTED:
			virtualizationInfo->name = "Virtualization detection not supported";
			break;
		case J9HYPERVISOR_PRESENT:
			j9hypervisor_get_hypervisor_info(&vendorDetails);
			virtualizationInfo->name = vendorDetails.hypervisorName;
			break;
		default:
			virtualizationInfo->name = "Error getting virtualization information";
			break;
		}
	}

	/**
	 * Initialize OSInformationEntry.
	 *
	 * @param vm[in] the J9JavaVM
	 */
	static void initializeOSInformation(J9JavaVM *vm, JfrBuildResult *result)
	{
		PORT_ACCESS_FROM_JAVAVM(vm);

		/* Build OS Version string from os.name, os.version and os.arch properties */
		const char *osName = getSystemProp(vm, "os.name");
		const char *osVersion = j9sysinfo_get_OS_version();
		const char *osArch = getSystemProp(vm, "os.arch");

		UDATA len = 3 + strlen(osName) + strlen(osVersion) + strlen(osArch);

		getJFRConstantEvents(vm)->OSInfoEntry.osVersion = (char *)j9mem_allocate_memory(len, J9MEM_CATEGORY_JFR);
		char *buffer = getJFRConstantEvents(vm)->OSInfoEntry.osVersion;
		if (NULL == buffer) {
			*result = OutOfMemory;
			return;
		}

		memcpy(buffer, osName, strlen(osName));
		buffer += strlen(osName);
		*buffer = ' ';
		buffer++;

		memcpy(buffer, osVersion, strlen(osVersion));
		buffer += strlen(osVersion);
		*buffer = ' ';
		buffer++;

		memcpy(buffer, osArch, strlen(osArch));
		buffer += strlen(osArch);
		*buffer = '\0';
	}

	/**
	 * Free OSInformationEntry.
	 *
	 * @param vm[in] the J9JavaVM
	 */
	static void freeOSInformation(J9JavaVM *vm)
	{
		JFRConstantEvents *jfrConstantEvents = getJFRConstantEvents(vm);
		if (NULL != jfrConstantEvents) {
			PORT_ACCESS_FROM_JAVAVM(vm);
			j9mem_free_memory(jfrConstantEvents->OSInfoEntry.osVersion);
			jfrConstantEvents->OSInfoEntry.osVersion = NULL;
		}
	}

	/**
	 * Initialize GCHeapConfigurationEntry
	 *
	 * @param vm[in] the J9JavaVM
	 */
	static void initializeGCHeapConfigurationEvent(J9JavaVM *vm)
	{
		J9MemoryManagerFunctions *mmFuncs = vm->memoryManagerFunctions;
		GCHeapConfigurationEntry *gcConfiguration = &(getJFRConstantEvents(vm)->GCHeapConfigEntry);

		gcConfiguration->minSize = mmFuncs->j9gc_get_initial_heap_size(vm);
		gcConfiguration->maxSize = mmFuncs->j9gc_get_maximum_heap_size(vm);
		gcConfiguration->initialSize = gcConfiguration->minSize;
		uintptr_t value = 0;
		gcConfiguration->usesCompressedOops = mmFuncs->j9gc_modron_getConfigurationValueForKey(vm, j9gc_modron_configuration_compressObjectReferences, &value) ? value : 0;
		gcConfiguration->compressedOopsMode = ZeroBased;
		gcConfiguration->objectAlignment = vm->objectAlignmentInBytes;
		gcConfiguration->heapAddressBits = J9JAVAVM_REFERENCE_SIZE(vm) * 8;
	}

	/**
	 * Initialize YoungGenerationConfigurationEntry
	 *
	 * @param vm[in] the J9JavaVM
	 */
	static void initializeYoungGenerationConfigurationEvent(J9JavaVM *vm)
	{
		J9MemoryManagerFunctions *mmFuncs = vm->memoryManagerFunctions;
		YoungGenerationConfigurationEntry *youngGenConfiguration = &(getJFRConstantEvents(vm)->YoungGenConfigEntry);

		youngGenConfiguration->minSize = mmFuncs->j9gc_get_minimum_young_generation_size(vm);
		youngGenConfiguration->maxSize = mmFuncs->j9gc_get_maximum_young_generation_size(vm);
		if (0 != youngGenConfiguration->maxSize) {
			youngGenConfiguration->newRatio = (mmFuncs->j9gc_get_maximum_heap_size(vm) / youngGenConfiguration->maxSize) - 1;
		} else {
			youngGenConfiguration->newRatio = 0;
		}
	}

	/**
	 * Initialize GCConfigurationEntry
	 *
	 * @param vm[in] the J9JavaVM
	 */
	static void initializeGCConfigurationEvent(J9JavaVM *vm)
	{
		J9MemoryManagerFunctions *mmFuncs = vm->memoryManagerFunctions;
		GCConfigurationEntry *gcConfiguration = &(getJFRConstantEvents(vm)->GCConfigEntry);
		uintptr_t value = 0;

		/* Determine young and old collector names based on GC policy. */
		switch (vm->gcPolicy) {
		case J9_GC_POLICY_GENCON:
			gcConfiguration->youngCollector = Scavenge;
			gcConfiguration->oldCollector = Global;
			break;
		case J9_GC_POLICY_OPTAVGPAUSE:
		case J9_GC_POLICY_OPTTHRUPUT:
		case J9_GC_POLICY_METRONOME:
			gcConfiguration->youngCollector = Default;
			gcConfiguration->oldCollector = Global;
			break;
		case J9_GC_POLICY_BALANCED:
			gcConfiguration->youngCollector = PartialGarbageCollect;
			gcConfiguration->oldCollector = GlobalGarbageCollect;
			break;
		case J9_GC_POLICY_NOGC:
			gcConfiguration->youngCollector = Epsilon;
			gcConfiguration->oldCollector = Epsilon;
			break;
		default:
			gcConfiguration->youngCollector = Default;
			gcConfiguration->oldCollector = Default;
			break;
		}

		/* Parallel GC thread count. */
		gcConfiguration->parallelGCThreads = mmFuncs->j9gc_modron_getConfigurationValueForKey(vm, j9gc_modron_configuration_gcThreadCount, &value) ? (U_32)value : 0;

		/* Concurrent GC thread count. */
		value = 0;
		gcConfiguration->concurrentGCThreads = mmFuncs->j9gc_modron_getConfigurationValueForKey(vm, j9gc_modron_configuration_gcConcurrentThreadCount, &value) ? (U_32)value : 0;

		/* Whether dynamic GC thread count is used. */
		value = 0;
		gcConfiguration->usesDynamicGCThreads = mmFuncs->j9gc_modron_getConfigurationValueForKey(vm, j9gc_modron_configuration_gcUsesDynamicThreads, &value) ? (BOOLEAN)value : FALSE;

		/* System.gc() is never concurrent in OpenJ9. */
		gcConfiguration->isExplicitGCConcurrent = FALSE;

		/* Whether explicit GC (System.gc()) is disabled. */
		gcConfiguration->isExplicitGCDisabled = mmFuncs->j9gc_get_explicit_GC_disabled(vm);

		/* Pause target in milliseconds. Use the GC policy specific pause target where applicable,
		 * or -1 to indicate "not applicable" for policies without a pause target concept.
		 */
		MM_GCExtensions *gcExtensions = MM_GCExtensions::getExtensions(vm);
		switch (vm->gcPolicy) {
		case J9_GC_POLICY_METRONOME:
			/* beatMicro is in microseconds; convert to milliseconds. */
			gcConfiguration->pauseTarget = (I_64)(gcExtensions->beatMicro / 1000);
			break;
		case J9_GC_POLICY_BALANCED:
			gcConfiguration->pauseTarget = (I_64)gcExtensions->tarokTargetMaxPauseTime;
			break;
		default:
			gcConfiguration->pauseTarget = -1;
			break;
		}

		/* OpenJ9 does not have a GC time ratio concept; use 0 to indicate not applicable. */
		gcConfiguration->gcTimeRatio = 0;
	}

	/**
	 * Initialize GCSurvivorConfigurationEntry
	 *
	 * @param vm[in] the J9JavaVM
	 */
	static void initializeGCSurvivorConfigurationEvent(J9JavaVM *vm)
	{
		J9MemoryManagerFunctions *mmFuncs = vm->memoryManagerFunctions;
		GCSurvivorConfigurationEntry *survivorConfiguration = &(getJFRConstantEvents(vm)->GCSurvivorConfigEntry);

		survivorConfiguration->maxTenuringThreshold = (U_8)mmFuncs->j9gc_get_max_tenuring_threshold(vm);
		survivorConfiguration->initialTenuringThreshold = (U_8)mmFuncs->j9gc_get_initial_tenuring_threshold(vm);
	}

	/**
	 * Initialize GCTLABConfigurationEntry
	 *
	 * @param vm[in] the J9JavaVM
	 */
	static void initializeGCTLABConfigurationEvent(J9JavaVM *vm)
	{
		J9MemoryManagerFunctions *mmFuncs = vm->memoryManagerFunctions;
		GCTLABConfigurationEntry *tlabConfiguration = &(getJFRConstantEvents(vm)->GCTLABConfigEntry);

		tlabConfiguration->usesTLABs = mmFuncs->j9gc_is_tlab_enabled(vm);
		tlabConfiguration->minTLABSize = mmFuncs->j9gc_get_tlh_minimum_size(vm);
		/* The closest OMR equivalent to tlabRefillWasteLimit is abandonSize:
		 * max(tlhMinimumSize, refreshSize / 2). tlhMaxAbandonSize is a cycle-average
		 * estimate of this value maintained by TLHAllocationSupport::restart() across
		 * all threads. Initialised to tlhMaximumSize / 2 before any GC cycle has run.
		 */
		tlabConfiguration->tlabRefillWasteLimit = mmFuncs->j9gc_get_tlh_refill_waste_limit(vm);
	}

	static uintptr_t recordSystemProcessEvent(uintptr_t pid, const char *commandLine, void *userData)
	{
		VM_JFRConstantPoolTypes *constantPoolTypes = reinterpret_cast<VM_JFRConstantPoolTypes *>(userData);
		PORT_ACCESS_FROM_JAVAVM(constantPoolTypes->_vm);
		J9Pool *systemProcessTable = constantPoolTypes->getSystemProcessTable();
		UDATA cmdLength = strlen(commandLine);
		char *commandLineCopy = reinterpret_cast<char *>(j9mem_allocate_memory(cmdLength + 1, J9MEM_CATEGORY_JFR));
		if (NULL == commandLineCopy) {
			constantPoolTypes->_buildResult = OutOfMemory;
			return ~(uintptr_t)0;
		}
		SystemProcessEntry *entry = reinterpret_cast<SystemProcessEntry *>(pool_newElement(systemProcessTable));
		if (NULL == entry) {
			j9mem_free_memory(commandLineCopy);
			constantPoolTypes->_buildResult = OutOfMemory;
			return ~(uintptr_t)0;
		}
		memcpy(commandLineCopy, commandLine, cmdLength + 1);
		entry->ticks = j9time_nano_time();
		entry->pid = pid;
		entry->commandLine = commandLineCopy;
		constantPoolTypes->_systemProcessStringSizeTotal += cmdLength;
		constantPoolTypes->_systemProcessCount += 1;
		return 0;
	}

	void loadSystemProcesses(J9VMThread *currentThread)
	{
		OMRPORT_ACCESS_FROM_J9VMTHREAD(currentThread);
		omrsysinfo_get_processes(recordSystemProcessEvent, this);
	}

	static uintptr_t processNativeLibrariesCallback(const char *libraryName, void *lowAddress, void *highAddress, void *userData)
	{
		VM_JFRConstantPoolTypes *constantPoolTypes = reinterpret_cast<VM_JFRConstantPoolTypes *>(userData);
		J9Pool *nativeLibrariesTable = constantPoolTypes->_nativeLibrariesTable;
		NativeLibraryEntry *firstNativeLibraryEntry = constantPoolTypes->_firstNativeLibraryEntry;
		NativeLibraryEntry *previousNativeLibraryEntry = constantPoolTypes->_previousNativeLibraryEntry;
		NativeLibraryEntry *entry = firstNativeLibraryEntry;
		PORT_ACCESS_FROM_JAVAVM(constantPoolTypes->_vm);
		for (; NULL != entry; entry = entry->next) {
			if (0 == strcmp(entry->name, libraryName)) {
				if (entry->addressLow > (UDATA)lowAddress) {
					entry->addressLow = (UDATA)lowAddress;
				}
				if (entry->addressHigh < (UDATA)highAddress) {
					entry->addressHigh = (UDATA)highAddress;
				}
				return 0;
			}
		}
		size_t libraryNameLength = strlen(libraryName);
		char *libraryNameCopy = (char *)j9mem_allocate_memory(libraryNameLength + 1, J9MEM_CATEGORY_JFR);
		if (NULL == libraryNameCopy) {
			/* Allocation for library name failed. */
			constantPoolTypes->_buildResult = OutOfMemory;
			return 1;
		}
		NativeLibraryEntry *newEntry = reinterpret_cast<NativeLibraryEntry *>(pool_newElement(nativeLibrariesTable));
		if (NULL == newEntry) {
			/* Allocation failed. */
			j9mem_free_memory(libraryNameCopy);
			constantPoolTypes->_buildResult = OutOfMemory;
			return 1;
		}
		memcpy(libraryNameCopy, libraryName, libraryNameLength + 1);
		newEntry->ticks = j9time_nano_time();
		newEntry->name = libraryNameCopy;
		newEntry->addressLow = (UDATA)lowAddress;
		newEntry->addressHigh = (UDATA)highAddress;
		newEntry->next = NULL;
		constantPoolTypes->_nativeLibrariesCount += 1;
		constantPoolTypes->_nativeLibraryPathSizeTotal += libraryNameLength;
		if (NULL != previousNativeLibraryEntry) {
			previousNativeLibraryEntry->next = newEntry;
		} else {
			constantPoolTypes->_firstNativeLibraryEntry = newEntry;
		}
		constantPoolTypes->_previousNativeLibraryEntry = newEntry;
		return 0;
	}

	void loadNativeLibraries(J9VMThread *currentThread)
	{
		OMRPORT_ACCESS_FROM_J9VMTHREAD(currentThread);
		omrsl_get_libraries(processNativeLibrariesCallback, this);
	}

	void loadModuleRequireAndModuleExportEvents()
	{
		J9InternalVMFunctions *vmFuncs = _vm->internalVMFunctions;
		J9ClassLoaderWalkState walkState;
		J9ClassLoader *classLoader = vmFuncs->allClassLoadersStartDo(&walkState, _vm, 0);
		int64_t time = j9time_nano_time();
#if defined(J9VM_THR_PREEMPTIVE)
		omrthread_monitor_enter(_vm->classLoaderModuleAndLocationMutex);
#endif /* defined(J9VM_THR_PREEMPTIVE) */

		while (NULL != classLoader) {
			J9HashTableState moduleWalkState;
			J9Module **modulePtr = (J9Module **)hashTableStartDo(classLoader->moduleHashTable, &moduleWalkState);
			J9HashTableState packageWalkState;
			J9Package **packagePtr = NULL;

			while (NULL != modulePtr) {
				J9HashTableState fromModuleWalkState;
				J9Module **fromModulePtr = (J9Module **)hashTableStartDo((*modulePtr)->readAccessHashTable, &fromModuleWalkState);
				while (NULL != fromModulePtr) {
					ModuleRequireEntry *entry = (ModuleRequireEntry *)pool_newElement(_moduleRequireTable);

					if (NULL == entry) {
						_buildResult = OutOfMemory;
						goto done;
					}

					entry->ticks = time;
					entry->sourceModuleIndex = addModuleEntry(*fromModulePtr);
					if (isResultNotOKay()) goto done;

					entry->requiredModuleIndex= addModuleEntry(*modulePtr);
					if (isResultNotOKay()) goto done;

					_moduleRequireCount += 1;

					fromModulePtr = (J9Module **)hashTableNextDo(&fromModuleWalkState);
				}

				modulePtr = (J9Module **)hashTableNextDo(&moduleWalkState);
			}

			packagePtr = (J9Package **)hashTableStartDo(classLoader->packageHashTable, &packageWalkState);
			while (NULL != packagePtr) {
				J9HashTableState toModuleWalkState;
				J9Module **toModulePtr = (J9Module **)hashTableStartDo((*packagePtr)->exportsHashTable, &toModuleWalkState);
				while (NULL != toModulePtr) {
					U_32 exportedPackageIndex = addPackageEntry((*packagePtr)->module, *packagePtr, TRUE);
					/* Skip this entry if no class from the package has been loaded. */
					if (0 != exportedPackageIndex) {
						ModuleExportEntry *entry = (ModuleExportEntry *)pool_newElement(_moduleExportTable);

						if (NULL == entry) {
							_buildResult = OutOfMemory;
							goto done;
						}

						entry->ticks = time;
						entry->exportedPackageIndex = exportedPackageIndex;
						if (isResultNotOKay()) goto done;

						entry->targetModuleIndex = addModuleEntry(*toModulePtr);
						if (isResultNotOKay()) goto done;

						_moduleExportCount += 1;
					}

					toModulePtr  = (J9Module **)hashTableNextDo(&toModuleWalkState);
				}

				packagePtr = (J9Package **)hashTableNextDo(&packageWalkState);
			}

			classLoader = vmFuncs->allClassLoadersNextDo(&walkState);
		}
done:
#if defined(J9VM_THR_PREEMPTIVE)
		omrthread_monitor_exit(_vm->classLoaderModuleAndLocationMutex);
#endif /* defined(J9VM_THR_PREEMPTIVE) */
		vmFuncs->allClassLoadersEndDo(&walkState);
	}

	/**
	 * @brief Generate and add ClassLoaderStatistics events to _classLoaderStatisticsTable.
	 *
	 * @param currentThread[in] The pointer to the current J9VMThread
	 */
	void loadClassLoaderStatisticsEvents(J9VMThread *currentThread)
	{
		J9InternalVMFunctions *vmFuncs = _vm->internalVMFunctions;
		J9ClassLoaderWalkState walkState;
		J9ClassLoader *classLoader = vmFuncs->allClassLoadersStartDo(&walkState, _vm, 0);
		int64_t time = j9time_nano_time();

#if defined(J9VM_THR_PREEMPTIVE)
		omrthread_monitor_enter(_vm->classTableMutex);
#endif /* defined(J9VM_THR_PREEMPTIVE) */

		while (NULL != classLoader) {
			ClassLoaderStatisticsEntry *entry = (ClassLoaderStatisticsEntry *)pool_newElement(_classLoaderStatisticsTable);
			if (NULL == entry) {
				_buildResult = OutOfMemory;
				goto done;
			}
			memset(entry, 0, sizeof(*entry));

			entry->ticks = time;
			entry->classLoaderIndex = addClassLoaderEntry(classLoader);
			if (isResultNotOKay()) {
				goto done;
			}
			j9object_t parentLoaderObject = J9VMJAVALANGCLASSLOADER_PARENT(currentThread, classLoader->classLoaderObject);
			if (NULL != parentLoaderObject) {
				J9ClassLoader *parentClassLoader = J9VMJAVALANGCLASSLOADER_VMREF(currentThread, parentLoaderObject);
				if (NULL != parentClassLoader) {
					entry->parentClassLoaderIndex = addClassLoaderEntry(parentClassLoader);
					if (isResultNotOKay()) {
						goto done;
					}
				}
			}
			entry->classLoaderData = (U_64)classLoader;

			VM_JFRUtils::getClassloaderStats(_vm, classLoader, &(entry->classCount), &(entry->chunkSize), &(entry->blockSize));

			entry->hiddenClassCount = 0;
			entry->hiddenChunkSize = 0;
			entry->hiddenBlockSize = 0;

			classLoader = vmFuncs->allClassLoadersNextDo(&walkState);
		}

done:
#if defined(J9VM_THR_PREEMPTIVE)
		omrthread_monitor_exit(_vm->classTableMutex);
#endif /* defined(J9VM_THR_PREEMPTIVE) */

		vmFuncs->allClassLoadersEndDo(&walkState);
	}

	/**
	 * @brief Generate and add ThreadDump events to _threadDumpTable.
	 * This function is only used by JFR v1.
	 *
	 * @param currentThread[in] The pointer to the current J9VMThread
	 */
	void loadThreadDumpEvents(J9VMThread *currentThread)
	{
		J9JavaVM *vm = currentThread->javaVM;
		PORT_ACCESS_FROM_JAVAVM(vm);
		UDATA bufferSize = vm->peakThreadCount * VM_JFRUtils::THREAD_DUMP_EVENT_SIZE_PER_THREAD;
		ThreadDumpEntry *entry = (ThreadDumpEntry *)pool_newElement(_threadDumpTable);

		if (NULL == entry) {
			_buildResult = OutOfMemory;
			goto done;
		}

		entry->ticks = (I_64)j9time_nano_time();
		entry->result = (U_8 *)j9mem_allocate_memory(sizeof(U_8) * bufferSize, J9MEM_CATEGORY_JFR);
		if (NULL == entry->result) {
			_buildResult = OutOfMemory;
			goto done;
		}
		entry->resultLength = getThreadDump(currentThread, entry->result, bufferSize);

		_threadDumpCount += 1;

	done:
		return;
	}

   /**
	* @brief Generate and add ThreadAllocationStatistics events to _threadAllocationStatisticsTable.
	*/
	void loadThreadAllocationStatisticsEvents()
	{
		int64_t time = j9time_nano_time();
		J9InternalVMFunctions *vmFuncs = _vm->internalVMFunctions;
		J9MemoryManagerFunctions *mmfns = _vm->memoryManagerFunctions;

		Assert_VM_mustHaveVMAccess(_currentThread);
		vmFuncs->acquireExclusiveVMAccess(_currentThread);

		J9VMThread *walkThread = J9_LINKED_LIST_START_DO(_vm->mainThread);

		while (NULL != walkThread) {
			ThreadAllocationStatisticsEntry *entry = (ThreadAllocationStatisticsEntry *)pool_newElement(_threadAllocationStatisticsTable);
			if (NULL == entry) {
				_buildResult = OutOfMemory;
				break;
			}
			memset(entry, 0, sizeof(*entry));

			entry->ticks = time;
			entry->threadIndex = getThreadTID(_currentThread, walkThread);
			if (isResultNotOKay()) {
				goto done;
			}
			UDATA allocated = 0;
			mmfns->j9gc_get_cumulative_bytes_allocated_by_thread(walkThread, &allocated);
			entry->allocated = (U_64)allocated;

			_threadAllocationStatisticsCount += 1;
			walkThread = J9_LINKED_LIST_NEXT_DO(_vm->mainThread, walkThread);
		}
done:
		vmFuncs->releaseExclusiveVMAccess(_currentThread);
	}

	VM_JFRConstantPoolTypes(J9VMThread *currentThread, bool newChunk)
		: _currentThread(currentThread)
		, _vm(currentThread->javaVM)
		, _buildResult(OK)
		, _debug(false)
		, privatePortLibrary(_vm->portLibrary)
		, _newChunk(newChunk)
		, _jfrV2(isJFRV2SupportEnabled(_vm))
		, _classTable(NULL)
		, _packageTable(NULL)
		, _moduleTable(NULL)
		, _classLoaderTable(NULL)
		, _methodTable(NULL)
		, _stackTraceTable(NULL)
		, _stringUTF8Table(NULL)
		, _threadTable(NULL)
		, _threadGroupTable(NULL)
		, _classCount(0)
		, _packageCount(0)
		, _moduleCount(0)
		, _classLoaderCount(0)
		, _methodCount(0)
		, _stackTraceCount(0)
		, _stackFrameCount(0)
		, _stringUTF8Count(0)
		, _threadCount(0)
		, _threadGroupCount(0)
		, _networkInterfaceNameCount(0)
		, _executionSampleTable(NULL)
		, _executionSampleCount(0)
		, _threadStartTable(NULL)
		, _threadStartCount(0)
		, _threadEndTable(NULL)
		, _threadEndCount(0)
		, _threadSleepTable(NULL)
		, _threadSleepCount(0)
		, _monitorWaitTable(NULL)
		, _monitorWaitCount(0)
		, _monitorEnterTable(NULL)
		, _monitorEnterCount(0)
		, _threadParkTable(NULL)
		, _threadParkCount(0)
		, _cpuLoadTable(NULL)
		, _cpuLoadCount(0)
		, _threadCPULoadTable(NULL)
		, _threadCPULoadCount(0)
		, _classLoadingStatisticsTable(NULL)
		, _classLoadingStatisticsCount(0)
		, _classLoaderStatisticsTable(NULL)
		, _classLoaderStatisticsCount(0)
		, _threadContextSwitchRateTable(NULL)
		, _threadContextSwitchRateCount(0)
		, _threadStatisticsTable(NULL)
		, _threadStatisticsCount(0)
		, _systemProcessTable(NULL)
		, _systemProcessCount(0)
		, _systemProcessStringSizeTotal(0)
		, _nativeLibrariesTable(NULL)
		, _nativeLibrariesCount(0)
		, _nativeLibraryPathSizeTotal(0)
		, _systemGCTable(NULL)
		, _systemGCCount(0)
		, _moduleRequireTable(NULL)
		, _moduleRequireCount(0)
		, _moduleExportTable(NULL)
		, _moduleExportCount(0)
		, _oldGarbageCollectionTable(NULL)
		, _oldGarbageCollectionCount(0)
		, _youngGarbageCollectionTable(NULL)
		, _youngGarbageCollectionCount(0)
		, _garbageCollectionTable(NULL)
		, _garbageCollectionCount(0)
		, _gcHeapSummaryTable(NULL)
		, _gcHeapSummaryCount(0)
		, _networkUtilizationTable(NULL)
		, _networkUtilizationCount(0)
		, _dataLossTable(NULL)
		, _dataLossCount(0)
		, _threadDumpTable(NULL)
		, _threadDumpCount(0)
		, _threadAllocationStatisticsTable(NULL)
		, _threadAllocationStatisticsCount(0)
		, _physicalMemoryTable(NULL)
		, _physicalMemoryCount(0)
		, _javaEventDataTable(NULL)
		, _javaEventDataCount(0)
		, _objectAllocationSampleTable(NULL)
		, _objectAllocationSampleCount(0)
		, _shouldWriteJVMInformation(false)
		, _shouldWriteCPUInformationEvent(false)
		, _shouldWriteVirtualizationInformationEvent(false)
		, _shouldWriteOSInformationEvent(false)
		, _shouldWriteInitialSystemPropertyEvents(false)
		, _shouldWriteInitialEnvironmentVariableEvents(false)
		, _shouldWritewriteGCHeapConfigurationEvent(false)
		, _shouldWriteYoungGenerationConfigurationEvent(false)
		, _shouldWriteGCConfigurationEvent(false)
		, _shouldWriteGCTLABConfigurationEvent(false)
		, _shouldWriteSystemProcess(false)
		, _shouldWriteNativeLibrary(false)
		, _shouldWriteModuleRequire(false)
		, _shouldWriteModuleExport(false)
		, _shouldWriteGCSurvivorConfigurationEvent(false)
		, _previousStackTraceEntry(NULL)
		, _firstStackTraceEntry(NULL)
		, _previousThreadEntry(NULL)
		, _firstThreadEntry(NULL)
		, _previousThreadGroupEntry(NULL)
		, _firstThreadGroupEntry(NULL)
		, _previousModuleEntry(NULL)
		, _firstModuleEntry(NULL)
		, _previousNetworkInterfaceNameEntry(NULL)
		, _firstNetworkInterfaceNameEntry(NULL)
		, _previousMethodEntry(NULL)
		, _firstMethodEntry(NULL)
		, _previousClassEntry(NULL)
		, _firstClassEntry(NULL)
		, _previousClassloaderEntry(NULL)
		, _firstClassloaderEntry(NULL)
		, _previousPackageEntry(NULL)
		, _firstPackageEntry(NULL)
		, _firstNativeLibraryEntry(NULL)
		, _previousNativeLibraryEntry(NULL)
		, _requiredBufferSize(0)
	{
		_classTable = hashTableNew(OMRPORT_FROM_J9PORT(privatePortLibrary), J9_GET_CALLSITE(), 0, sizeof(ClassEntry), sizeof(ClassEntry *), 0, J9MEM_CATEGORY_JFR, jfrClassHashFn, jfrClassHashEqualFn, NULL, _vm);
		if (NULL == _classTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_packageTable = hashTableNew(OMRPORT_FROM_J9PORT(privatePortLibrary), J9_GET_CALLSITE(), 0, sizeof(PackageEntry), sizeof(PackageEntry *), 0, J9MEM_CATEGORY_JFR, jfrPackageHashFn, jfrPackageHashEqualFn, NULL, _vm);
		if (NULL == _packageTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_classLoaderTable = hashTableNew(OMRPORT_FROM_J9PORT(privatePortLibrary), J9_GET_CALLSITE(), 0, sizeof(ClassloaderEntry), sizeof(J9ClassLoader *), 0, J9MEM_CATEGORY_JFR, classloaderHashFn, classloaderHashEqualFn, NULL, _vm);
		if (NULL == _classLoaderTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_methodTable = hashTableNew(OMRPORT_FROM_J9PORT(privatePortLibrary), J9_GET_CALLSITE(), 0, sizeof(MethodEntry), sizeof(J9ROMMethod *), 0, J9MEM_CATEGORY_JFR, methodHashFn, methodHashEqualFn, NULL, _vm);
		if (NULL == _methodTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_stringUTF8Table = hashTableNew(OMRPORT_FROM_J9PORT(privatePortLibrary), J9_GET_CALLSITE(), 0, sizeof(StringUTF8Entry), sizeof(StringUTF8Entry *), 0, J9MEM_CATEGORY_JFR, jfrStringUTF8HashFn, jfrStringUTF8HashEqualFn, NULL, _vm);
		if (NULL == _stringUTF8Table) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_moduleTable = hashTableNew(OMRPORT_FROM_J9PORT(privatePortLibrary), J9_GET_CALLSITE(), 0, sizeof(ModuleEntry), sizeof(ModuleEntry *), 0, J9MEM_CATEGORY_JFR, jfrModuleHashFn, jfrModuleHashEqualFn, NULL, _vm);
		if (NULL == _moduleTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_stackTraceTable = hashTableNew(OMRPORT_FROM_J9PORT(privatePortLibrary), J9_GET_CALLSITE(), 0, sizeof(StackTraceEntry), sizeof(U_64), 0, J9MEM_CATEGORY_JFR, stackTraceHashFn, stackTraceHashEqualFn, NULL, _vm);
		if (NULL == _stackTraceTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_threadGroupTable = hashTableNew(OMRPORT_FROM_J9PORT(privatePortLibrary), J9_GET_CALLSITE(), 0, sizeof(ThreadGroupEntry), sizeof(U_64), 0, J9MEM_CATEGORY_JFR, threadGroupHashFn, threadGroupHashEqualFn, NULL, _vm);
		if (NULL == _threadGroupTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_threadTable = pool_new(sizeof(ThreadEntry), 0, sizeof(U_64), 0, J9_GET_CALLSITE(), OMRMEM_CATEGORY_VM, POOL_FOR_PORT(privatePortLibrary));
		if (NULL == _threadTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_executionSampleTable = pool_new(sizeof(ExecutionSampleEntry), 0, sizeof(U_64), 0, J9_GET_CALLSITE(), OMRMEM_CATEGORY_VM, POOL_FOR_PORT(privatePortLibrary));
		if (NULL == _executionSampleTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_threadStartTable = pool_new(sizeof(ThreadStartEntry), 0, sizeof(U_64), 0, J9_GET_CALLSITE(), OMRMEM_CATEGORY_VM, POOL_FOR_PORT(privatePortLibrary));
		if (NULL == _threadStartTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_threadEndTable = pool_new(sizeof(ThreadEndEntry), 0, sizeof(U_64), 0, J9_GET_CALLSITE(), OMRMEM_CATEGORY_VM, POOL_FOR_PORT(privatePortLibrary));
		if (NULL == _threadEndTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_threadSleepTable = pool_new(sizeof(ThreadSleepEntry), 0, sizeof(U_64), 0, J9_GET_CALLSITE(), OMRMEM_CATEGORY_VM, POOL_FOR_PORT(privatePortLibrary));
		if (NULL == _threadEndTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_monitorWaitTable = pool_new(sizeof(MonitorWaitEntry), 0, sizeof(U_64), 0, J9_GET_CALLSITE(), OMRMEM_CATEGORY_VM, POOL_FOR_PORT(privatePortLibrary));
		if (NULL == _monitorWaitTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_monitorEnterTable = pool_new(sizeof(MonitorEnterEntry), 0, sizeof(U_64), 0, J9_GET_CALLSITE(), OMRMEM_CATEGORY_VM, POOL_FOR_PORT(privatePortLibrary));
		if (NULL == _monitorEnterTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_threadParkTable = pool_new(sizeof(ThreadParkEntry), 0, sizeof(U_64), 0, J9_GET_CALLSITE(), OMRMEM_CATEGORY_VM, POOL_FOR_PORT(privatePortLibrary));
		if (NULL == _threadParkTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_cpuLoadTable = pool_new(sizeof(CPULoadEntry), 0, sizeof(U_64), 0, J9_GET_CALLSITE(), OMRMEM_CATEGORY_VM, POOL_FOR_PORT(privatePortLibrary));
		if (NULL == _cpuLoadTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_threadCPULoadTable = pool_new(sizeof(ThreadCPULoadEntry), 0, sizeof(U_64), 0, J9_GET_CALLSITE(), OMRMEM_CATEGORY_VM, POOL_FOR_PORT(privatePortLibrary));
		if (NULL == _threadCPULoadTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_classLoadingStatisticsTable = pool_new(sizeof(ClassLoadingStatisticsEntry), 0, sizeof(U_64), 0, J9_GET_CALLSITE(), OMRMEM_CATEGORY_VM, POOL_FOR_PORT(privatePortLibrary));
		if (NULL == _classLoadingStatisticsTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_classLoaderStatisticsTable = pool_new(sizeof(ClassLoaderStatisticsEntry), 0, sizeof(U_64), 0, J9_GET_CALLSITE(), OMRMEM_CATEGORY_VM, POOL_FOR_PORT(privatePortLibrary));
		if (NULL == _classLoaderStatisticsTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_threadAllocationStatisticsTable = pool_new(sizeof(ThreadAllocationStatisticsEntry), 0, sizeof(U_64), 0, J9_GET_CALLSITE(), OMRMEM_CATEGORY_VM, POOL_FOR_PORT(privatePortLibrary));
		if (NULL == _threadAllocationStatisticsTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_threadContextSwitchRateTable = pool_new(sizeof(ThreadContextSwitchRateEntry), 0, sizeof(U_64), 0, J9_GET_CALLSITE(), OMRMEM_CATEGORY_VM, POOL_FOR_PORT(privatePortLibrary));
		if (NULL == _threadContextSwitchRateTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_threadStatisticsTable = pool_new(sizeof(ThreadStatisticsEntry), 0, sizeof(U_64), 0, J9_GET_CALLSITE(), OMRMEM_CATEGORY_VM, POOL_FOR_PORT(privatePortLibrary));
		if (NULL == _threadStatisticsTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_physicalMemoryTable = pool_new(sizeof(PhysicalMemoryEntry), 0, sizeof(U_64), 0, J9_GET_CALLSITE(), OMRMEM_CATEGORY_VM, POOL_FOR_PORT(privatePortLibrary));
		if (NULL == _physicalMemoryTable) {
			_buildResult = OutOfMemory;
			goto done;
		}


		_systemProcessTable = pool_new(sizeof(SystemProcessEntry), 0, sizeof(U_64), 0, J9_GET_CALLSITE(), OMRMEM_CATEGORY_VM, POOL_FOR_PORT(privatePortLibrary));
		if (NULL == _systemProcessTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_nativeLibrariesTable = pool_new(sizeof(NativeLibraryEntry), 0, sizeof(U_64), 0, J9_GET_CALLSITE(), OMRMEM_CATEGORY_VM, POOL_FOR_PORT(privatePortLibrary));
		if (NULL == _nativeLibrariesTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_systemGCTable = pool_new(sizeof(SystemGCEntry), 0, sizeof(U_64), 0, J9_GET_CALLSITE(), OMRMEM_CATEGORY_VM, POOL_FOR_PORT(privatePortLibrary));
		if (NULL == _systemGCTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_moduleRequireTable = pool_new(sizeof(ModuleRequireEntry), 0, sizeof(U_64), 0, J9_GET_CALLSITE(), OMRMEM_CATEGORY_VM, POOL_FOR_PORT(privatePortLibrary));
		if (NULL == _moduleRequireTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_moduleExportTable = pool_new(sizeof(ModuleExportEntry), 0, sizeof(U_64), 0, J9_GET_CALLSITE(), OMRMEM_CATEGORY_VM, POOL_FOR_PORT(privatePortLibrary));
		if (NULL == _moduleExportTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_oldGarbageCollectionTable = pool_new(sizeof(OldGarbageCollectionEntry), 0, sizeof(U_64), 0, J9_GET_CALLSITE(), OMRMEM_CATEGORY_VM, POOL_FOR_PORT(privatePortLibrary));
		if (NULL == _oldGarbageCollectionTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_youngGarbageCollectionTable = pool_new(sizeof(YoungGarbageCollectionEntry), 0, sizeof(U_64), 0, J9_GET_CALLSITE(), OMRMEM_CATEGORY_VM, POOL_FOR_PORT(privatePortLibrary));
		if (NULL == _youngGarbageCollectionTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_garbageCollectionTable = pool_new(sizeof(GarbageCollectionEntry), 0, sizeof(U_64), 0, J9_GET_CALLSITE(), OMRMEM_CATEGORY_VM, POOL_FOR_PORT(privatePortLibrary));
		if (NULL == _garbageCollectionTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_gcHeapSummaryTable = pool_new(sizeof(GCHeapSummaryEntry), 0, sizeof(U_64), 0, J9_GET_CALLSITE(), OMRMEM_CATEGORY_VM, POOL_FOR_PORT(privatePortLibrary));
		if (NULL == _gcHeapSummaryTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_networkUtilizationTable = pool_new(sizeof(NetworkUtilizationEntry), 0, sizeof(U_64), 0, J9_GET_CALLSITE(), OMRMEM_CATEGORY_VM, POOL_FOR_PORT(privatePortLibrary));
		if (NULL == _networkUtilizationTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_dataLossTable = pool_new(sizeof(DataLossEntry), 0, sizeof(U_64), 0, J9_GET_CALLSITE(), OMRMEM_CATEGORY_VM, POOL_FOR_PORT(privatePortLibrary));
		if (NULL == _dataLossTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_threadDumpTable = pool_new(sizeof(ThreadDumpEntry), 0, sizeof(U_64), 0, J9_GET_CALLSITE(), OMRMEM_CATEGORY_VM, POOL_FOR_PORT(privatePortLibrary));
		if (NULL == _threadDumpTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_javaEventDataTable = pool_new(sizeof(JavaEventDataEntry), 0, sizeof(UDATA), 0, J9_GET_CALLSITE(), OMRMEM_CATEGORY_VM, POOL_FOR_PORT(privatePortLibrary));
		if (NULL == _javaEventDataTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		_objectAllocationSampleTable = pool_new(
				sizeof(ObjectAllocationSampleEntry), 0, sizeof(U_64),
				0, J9_GET_CALLSITE(), OMRMEM_CATEGORY_VM, POOL_FOR_PORT(privatePortLibrary));
		if (NULL == _objectAllocationSampleTable) {
			_buildResult = OutOfMemory;
			goto done;
		}

		memset(&_defaultStringUTF8Entry, 0, sizeof(_defaultStringUTF8Entry));
		_defaultStringUTF8Entry.string = (J9UTF8 *)&nullString;

		memset(&_unknownClassStringUTF8Entry , 0, sizeof(_unknownClassStringUTF8Entry));
		_unknownClassStringUTF8Entry.string = (J9UTF8 *)&unknownClass;

		memset(&_nativeMethodStringUTF8Entry, 0, sizeof(_nativeMethodStringUTF8Entry));
		_nativeMethodStringUTF8Entry.string = (J9UTF8 *)&nativeMethod;

		memset(&_nativeMethodSignatureStringUTF8Entry, 0, sizeof(_nativeMethodSignatureStringUTF8Entry));
		_nativeMethodSignatureStringUTF8Entry.string = (J9UTF8 *)&nativeMethodSignature;
		if (NULL == _vm->jfrState.checkpointEventTables.stringUTF8Table) {
			/* Add reserved index for default entries. For strings zero is the empty or NULL string.
			 * For package zero is the default package, for Module zero is the unnamed module. ThreadGroup
			 * zero is NULL threadGroup.
			 */
			_stringUTF8Count += 5;
		} else {
			_globalStringTable = _vm->jfrState.checkpointEventTables.globalStringTable;
			_stringUTF8Count = _vm->jfrState.checkpointEventTables.globalStringTableCount;
		}

		memset(&_defaultPackageEntry, 0, sizeof(_defaultPackageEntry));
		_defaultPackageEntry.exported = TRUE;
		_defaultPackageEntry.symbolTableEntry = 4;
		_defaultPackageEntry.packageName = J9UTF8_DATA((J9UTF8 *)&defaultPackage);
		_defaultPackageEntry.packageNameLength = J9UTF8_LENGTH((J9UTF8 *)&defaultPackage);
		if (NULL == _vm->jfrState.checkpointEventTables.packageTable) {
			_packageCount += 1;
			_firstPackageEntry = &_defaultPackageEntry;
			_previousPackageEntry = _firstPackageEntry;
		} else {
			_packageCount = _vm->jfrState.checkpointEventTables.packageCount;
		}

		if (0 == _vm->jfrState.checkpointEventTables.moduleCount) {
			_moduleCount += 1;
			memset(&_defaultModuleEntry, 0, sizeof(_defaultModuleEntry));
			_firstModuleEntry = &_defaultModuleEntry;
			_previousModuleEntry = _firstModuleEntry;
		} else {
			_moduleCount = _vm->jfrState.checkpointEventTables.moduleCount;
		}

		if (0 == _vm->jfrState.checkpointEventTables.threadGroupCount) {
			_threadGroupCount += 1;
			memset(&_defaultThreadGroup, 0, sizeof(_defaultThreadGroup));
			_firstThreadGroupEntry = &_defaultThreadGroup;
			_previousThreadGroupEntry = _firstThreadGroupEntry;
		} else {
			_threadGroupCount = _vm->jfrState.checkpointEventTables.threadGroupCount;
		}

		if (0 == _vm->jfrState.checkpointEventTables.classCount) {
			_classCount += 1;
			memset(&_defaultClassEntry, 0, sizeof(_defaultClassEntry));
			_defaultClassEntry.nameStringUTF8Index = (U_32)UnknownClass;
			_firstClassEntry = &_defaultClassEntry;
			_previousClassEntry = _firstClassEntry;
		} else {
			_classCount = _vm->jfrState.checkpointEventTables.classCount;
		}

		if (0 == _vm->jfrState.checkpointEventTables.methodCount) {
			_methodCount += 1;
			memset(&_defaultMethodEntry, 0, sizeof(_defaultMethodEntry));
			_defaultMethodEntry.nameStringUTF8Index = (U_32)NativeMethod;
			_defaultMethodEntry.descriptorStringUTF8Index = (U_32)NativeMethodSignature;
			/* default class */
			_defaultMethodEntry.classIndex = 0;
			_firstMethodEntry = &_defaultMethodEntry;
			_previousMethodEntry = _firstMethodEntry;
		} else {
			_methodCount = _vm->jfrState.checkpointEventTables.methodCount;
		}

		_classLoaderCount = _vm->jfrState.checkpointEventTables.classLoaderCount;

		if (0 == _vm->jfrState.checkpointEventTables.stackTraceCount) {
			memset(&_defaultStackTraceEntry, 0, sizeof(_defaultStackTraceEntry));
			_firstStackTraceEntry = &_defaultStackTraceEntry;
			_previousStackTraceEntry = _firstStackTraceEntry;
			_stackTraceCount += 1;
		} else {
			_stackTraceCount = _vm->jfrState.checkpointEventTables.stackTraceCount;
		}

		/* Leave index 0 as a NULL entry for unknown notifier thread. */
		_threadCount += 1;
		addUnknownThreadEntry();

done:
		return;
	}

	~VM_JFRConstantPoolTypes()
	{
		if (_newChunk) {
			hashTableForEachDo(_threadGroupTable, &freeThreadGroupNameEntries, _currentThread);
			hashTableForEachDo(_stringUTF8Table, &freeUTF8Strings, _currentThread);
			j9mem_free_memory(_globalStringTable);
			if (NULL != _vm->jfrState.checkpointEventTables.classTable) {
				/* Free owned strings and tables persisted across prior chunks.
				 * Generation 1 has no persisted tables; generation > 1 has tables
				 * populated by copyToPersistentHashTable in prior non-final instances. */
				hashTableForEachDo(_vm->jfrState.checkpointEventTables.threadGroupTable, &freeThreadGroupNameEntries, _currentThread);
				hashTableForEachDo(_vm->jfrState.checkpointEventTables.stringUTF8Table, &freeUTF8Strings, _currentThread);
				hashTableFree(_vm->jfrState.checkpointEventTables.classTable);
				hashTableFree(_vm->jfrState.checkpointEventTables.packageTable);
				hashTableFree(_vm->jfrState.checkpointEventTables.moduleTable);
				hashTableFree(_vm->jfrState.checkpointEventTables.classLoaderTable);
				hashTableFree(_vm->jfrState.checkpointEventTables.methodTable);
				hashTableFree(_vm->jfrState.checkpointEventTables.threadGroupTable);
				hashTableFree(_vm->jfrState.checkpointEventTables.stringUTF8Table);

				_vm->jfrState.checkpointEventTables.classTable = NULL;
				_vm->jfrState.checkpointEventTables.packageTable = NULL;
				_vm->jfrState.checkpointEventTables.moduleTable = NULL;
				_vm->jfrState.checkpointEventTables.classLoaderTable = NULL;
				_vm->jfrState.checkpointEventTables.methodTable = NULL;
				_vm->jfrState.checkpointEventTables.threadGroupTable = NULL;
				_vm->jfrState.checkpointEventTables.stringUTF8Table = NULL;
				_vm->jfrState.checkpointEventTables.globalStringTable = NULL;
				_vm->jfrState.checkpointEventTables.classCount = 0;
				_vm->jfrState.checkpointEventTables.packageCount = 0;
				_vm->jfrState.checkpointEventTables.moduleCount = 0;
				_vm->jfrState.checkpointEventTables.classLoaderCount = 0;
				_vm->jfrState.checkpointEventTables.methodCount = 0;
				_vm->jfrState.checkpointEventTables.threadGroupCount = 0;
				_vm->jfrState.checkpointEventTables.globalStringTableCount = 0;
				_vm->jfrState.checkpointEventTables.globalStringTable = NULL;
				_vm->jfrState.checkpointEventTables.stackTraceCount = 0;
			}
			_vm->jfrState.chunkGeneration = 0;
		} else {
			if (isOkay()) {
				if (1 == _vm->jfrState.chunkGeneration && (NULL == _vm->jfrState.checkpointEventTables.classTable)) {
					/* Instead of allocating new tables to persist, simply use the existing tables.
					 * This is only done for the first generation. NULL check the class table as we may be dealing with
					 * a generation overflow.
					 */
					_vm->jfrState.checkpointEventTables.classTable = _classTable;
					_vm->jfrState.checkpointEventTables.packageTable = _packageTable;
					_vm->jfrState.checkpointEventTables.moduleTable = _moduleTable;
					_vm->jfrState.checkpointEventTables.classLoaderTable = _classLoaderTable;
					_vm->jfrState.checkpointEventTables.methodTable = _methodTable;
					_vm->jfrState.checkpointEventTables.threadGroupTable = _threadGroupTable;
					_vm->jfrState.checkpointEventTables.stringUTF8Table = _stringUTF8Table;
					_classTable = NULL;
					_packageTable = NULL;
					_moduleTable = NULL;
					_classLoaderTable = NULL;
					_methodTable = NULL;
					_threadGroupTable = NULL;
					_stringUTF8Table = NULL;
				} else {
					copyToPersistentHashTable(_vm->jfrState.checkpointEventTables.classTable, _classTable);
					copyToPersistentHashTable(_vm->jfrState.checkpointEventTables.packageTable, _packageTable);
					copyToPersistentHashTable(_vm->jfrState.checkpointEventTables.moduleTable, _moduleTable);
					copyToPersistentHashTable(_vm->jfrState.checkpointEventTables.classLoaderTable, _classLoaderTable);
					copyToPersistentHashTable(_vm->jfrState.checkpointEventTables.methodTable, _methodTable);
					copyToPersistentHashTable(_vm->jfrState.checkpointEventTables.threadGroupTable, _threadGroupTable);
					copyToPersistentHashTable(_vm->jfrState.checkpointEventTables.stringUTF8Table, _stringUTF8Table);
				}

				_vm->jfrState.checkpointEventTables.globalStringTable = _globalStringTable;
				_vm->jfrState.checkpointEventTables.globalStringTableCount += _newStringUTF8Count + _newPackageCount;
				_vm->jfrState.checkpointEventTables.classCount = _classCount;
				_vm->jfrState.checkpointEventTables.packageCount = _packageCount;
				_vm->jfrState.checkpointEventTables.moduleCount = _moduleCount;
				_vm->jfrState.checkpointEventTables.classLoaderCount = _classLoaderCount;
				_vm->jfrState.checkpointEventTables.methodCount = _methodCount;
				_vm->jfrState.checkpointEventTables.threadGroupCount = _threadGroupCount;
				_vm->jfrState.checkpointEventTables.stackTraceCount = _stackTraceCount;
			}
		}

		hashTableForEachDo(_stackTraceTable, &freeStackStraceEntries, _currentThread);
		pool_do(_threadTable, &freeThreadNameEntries, _currentThread);
		hashTableFree(_classTable);
		hashTableFree(_packageTable);
		hashTableFree(_moduleTable);
		hashTableFree(_classLoaderTable);
		hashTableFree(_methodTable);
		hashTableFree(_stackTraceTable);
		pool_kill(_threadTable);
		hashTableFree(_threadGroupTable);
		hashTableFree(_stringUTF8Table);
		pool_kill(_executionSampleTable);
		pool_kill(_threadStartTable);
		pool_kill(_threadEndTable);
		pool_kill(_threadSleepTable);
		pool_kill(_monitorWaitTable);
		pool_kill(_monitorEnterTable);
		pool_kill(_threadParkTable);
		pool_kill(_cpuLoadTable);
		pool_kill(_threadCPULoadTable);
		pool_kill(_classLoadingStatisticsTable);
		pool_kill(_classLoaderStatisticsTable);
		pool_kill(_threadContextSwitchRateTable);
		pool_kill(_threadStatisticsTable);
		pool_kill(_systemProcessTable);
		pool_kill(_nativeLibrariesTable);
		pool_kill(_systemGCTable);
		pool_kill(_moduleRequireTable);
		pool_kill(_moduleExportTable);
		pool_kill(_oldGarbageCollectionTable);
		pool_kill(_youngGarbageCollectionTable);
		pool_kill(_garbageCollectionTable);
		pool_kill(_gcHeapSummaryTable);
		pool_kill(_networkUtilizationTable);
		pool_kill(_dataLossTable);
		pool_kill(_threadDumpTable);
		pool_kill(_threadAllocationStatisticsTable);
		pool_kill(_physicalMemoryTable);
		pool_kill(_javaEventDataTable);
		pool_kill(_objectAllocationSampleTable);
		freeNetworkInterfaceNames();
	}

};
#endif /* defined(J9VM_OPT_JFR) */
#endif /* !defined(JFRCONSTANTPOOLTYPES_HPP_) */
