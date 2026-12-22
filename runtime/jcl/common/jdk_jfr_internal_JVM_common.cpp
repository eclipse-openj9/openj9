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

#include "j9.h"
#include "jni.h"
#include "jclprots.h"
#include "jvminit.h"
#include "ut_j9jcl.h"

#include "ObjectAccessBarrierAPI.hpp"
#include "VMHelpers.hpp"

extern "C" {

#define JFR_STRING_BUFFER_SIZE 256
#define JFR_CLASS_BUFFER_SIZE 32

/* Must match jdk.jfr.internal.LogTag. */
typedef enum JFRLogTagType {
	JFR = 0,
	JFR_SYSTEM = 1,
	JFR_SYSTEM_EVENT = 2,
	JFR_SYSTEM_SETTING = 3,
	JFR_SYSTEM_BYTECODE = 4,
	JFR_SYSTEM_PARSER = 5,
	JFR_SYSTEM_METADATA = 6,
	JFR_SYSTEM_STREAMING = 7,
	JFR_SYSTEM_THROTTLE = 8,
	JFR_METADATA = 9,
	JFR_EVENT = 10,
	JFR_SETTING = 11,
	JFR_DCMD = 12,
	JFR_START = 13
} JFRLogTagType;

#define JFRLOG_STRING_START_RECORDING "Starting a recording"

static void logJFRMessageHelper(J9VMThread *currentThread, jint jfrLogTagCombination, jint level, const char *utf8Message);
static void logJFRMessage(J9VMThread *currentThread, jint jfrLogTagCombination, jint level, j9object_t stringMessage);

/**
 * Convert jdk.jfr.internal.LogLevel to a string such as
 * "trace", "debug", "info", "warn", "error", or "invalid".
 *
 * @param level[in] one of JFRLogLevel
 *
 * @return "trace", "debug", "info", "warn", "error", or "invalid"
 */
static const char *
jfrLogLevelLookup(jint level)
{
	const char *jfrLogLevelString = JFRLOGLEVEL_STRING_INVALID;
	switch (level) {
	case JFRLOG_LEVEL_TRACE:
		jfrLogLevelString = JFRLOGLEVEL_STRING_TRACE;
		break;
	case JFRLOG_LEVEL_DEBUG:
		jfrLogLevelString = JFRLOGLEVEL_STRING_DEBUG;
		break;
	case JFRLOG_LEVEL_INFO:
		jfrLogLevelString = JFRLOGLEVEL_STRING_INFO;
		break;
	case JFRLOG_LEVEL_WARN:
		jfrLogLevelString = JFRLOGLEVEL_STRING_WARN;
		break;
	case JFRLOG_LEVEL_ERROR:
		jfrLogLevelString = JFRLOGLEVEL_STRING_ERROR;
		break;
	default:
		break;
	}
	return jfrLogLevelString;
}

/**
 * Convert jdk.jfr.internal.LogTag to JFRLogTagCombination.
 *
 * @param tagSetId[in] one of JFRLogTagType
 *
 * @return one of JFRLogTagCombination
 */
static JFRLogTagCombination
jfrLogTagLookup(jint tagSetId)
{
	JFRLogTagCombination jfrLogTagCombination = JFRCOMBINATION_JFRTAG_INVALID;
	switch (tagSetId) {
	case JFR:
		jfrLogTagCombination = JFRCOMBINATION_JFR;
		break;
	case JFR_SYSTEM:
		jfrLogTagCombination = JFRCOMBINATION_JFR_SYSTEM;
		break;
	case JFR_SYSTEM_EVENT:
		jfrLogTagCombination = JFRCOMBINATION_JFR_SYSTEM_EVENT;
		break;
	case JFR_SYSTEM_SETTING:
		jfrLogTagCombination = JFRCOMBINATION_JFR_SYSTEM_SETTING;
		break;
	case JFR_SYSTEM_BYTECODE:
		jfrLogTagCombination = JFRCOMBINATION_JFR_SYSTEM_BYTECODE;
		break;
	case JFR_SYSTEM_PARSER:
		jfrLogTagCombination = JFRCOMBINATION_JFR_SYSTEM_PARSER;
		break;
	case JFR_SYSTEM_METADATA:
		jfrLogTagCombination = JFRCOMBINATION_JFR_SYSTEM_METADATA;
		break;
	case JFR_SYSTEM_STREAMING:
		jfrLogTagCombination = JFRCOMBINATION_JFR_SYSTEM_STREAMING;
		break;
	case JFR_SYSTEM_THROTTLE:
		jfrLogTagCombination = JFRCOMBINATION_JFR_SYSTEM_THROTTLE;
		break;
	case JFR_METADATA:
		jfrLogTagCombination = JFRCOMBINATION_JFR_METADATA;
		break;
	case JFR_EVENT:
		jfrLogTagCombination = JFRCOMBINATION_JFR_EVENT;
		break;
	case JFR_SETTING:
		jfrLogTagCombination = JFRCOMBINATION_JFR_SETTING;
		break;
	case JFR_DCMD:
		jfrLogTagCombination = JFRCOMBINATION_JFR_DCMD;
		break;
	case JFR_START:
		jfrLogTagCombination = JFRCOMBINATION_JFR_START;
		break;
	default:
		break;
	}
	return jfrLogTagCombination;
}

void JNICALL
Java_jdk_jfr_internal_JVM_registerNatives(JNIEnv *env, jclass clazz)
{
	// TODO: implementation
}

void JNICALL
Java_jdk_jfr_internal_JVM_beginRecording(JNIEnv *env, jobject obj)
{
	J9VMThread *currentThread = (J9VMThread*) env;
	J9JavaVM *vm = currentThread->javaVM;
	J9InternalVMFunctions *vmFuncs = vm->internalVMFunctions;

	logJFRMessageHelper(currentThread, JFRCOMBINATION_JFR_SYSTEM, JFRLOG_LEVEL_TRACE, JFRLOG_STRING_START_RECORDING);
	vmFuncs->startJFRRecording(vm);
}

jlong JNICALL
Java_jdk_jfr_internal_JVM_counterTime(JNIEnv *env, jclass clazz)
{
	J9VMThread *currentThread = (J9VMThread *) env;
	PORT_ACCESS_FROM_VMC(currentThread);
	return (jlong) j9time_nano_time();
}

jboolean JNICALL
Java_jdk_jfr_internal_JVM_emitEvent(JNIEnv *env, jobject obj, jlong eventTypeId, jlong timestamp,
#if JAVA_SPEC_VERSION <= 17
		jlong when
#else /* JAVA_SPEC_VERSION <= 17 */
		jlong periodicType
#endif /* JAVA_SPEC_VERSION <= 17 */
)
{
	J9VMThread *currentThread = (J9VMThread *)env;
	J9JavaVM *vm = currentThread->javaVM;
	J9InternalVMFunctions *vmFuncs = vm->internalVMFunctions;
	jboolean result = JNI_FALSE;

	vmFuncs->internalEnterVMFromJNI(currentThread);
	result = vmFuncs->requestJFREvent(currentThread, eventTypeId);
	vmFuncs->internalExitVMToJNI(currentThread);

	return result;
}

void JNICALL
Java_jdk_jfr_internal_JVM_endRecording(JNIEnv *env, jobject obj)
{
	J9VMThread *currentThread = (J9VMThread*) env;
	J9JavaVM *vm = currentThread->javaVM;
	J9InternalVMFunctions *vmFuncs = vm->internalVMFunctions;

	vmFuncs->internalEnterVMFromJNI(currentThread);
	vmFuncs->stopJFRRecording(vm);
	/* A file still open here was opened by setOutput() for an in-memory recording's
	 * destination. Complete the chunk and close the file.
	 */
	if (NULL != vm->jfrState.jfrFileName) {
		vmFuncs->acquireExclusiveVMAccess(currentThread);
		vmFuncs->jfrDump(currentThread, TRUE);
		vmFuncs->setJFRRecordingFileName(vm, NULL);
		vmFuncs->releaseExclusiveVMAccess(currentThread);
	}
	vmFuncs->internalExitVMToJNI(currentThread);
}

jobject JNICALL
Java_jdk_jfr_internal_JVM_getAllEventClasses(JNIEnv *env, jobject obj)
{
	J9VMThread *currentThread = (J9VMThread*) env;
	J9JavaVM *vm = currentThread->javaVM;
	J9InternalVMFunctions *vmFuncs = vm->internalVMFunctions;
	J9MemoryManagerFunctions *mmFuncs = vm->memoryManagerFunctions;
	jobject result = NULL;

	vmFuncs->internalEnterVMFromJNI(currentThread);

	omrthread_monitor_enter(vm->jfrState.typeIDMonitor);

	/* First pass: count event classes with valid eventClass pointers across all classloaders. */
	UDATA eventCount = 0;
	J9ClassLoaderWalkState walkState;
	J9ClassLoader *classLoader = vmFuncs->allClassLoadersStartDo(&walkState, vm, 0);

	while (NULL != classLoader) {
		J9HashTable *typeIDTable = classLoader->typeIDs;
		if (NULL != typeIDTable) {
			J9HashTableState hashTableState = {0};
			J9JFRTypeID *entry = (J9JFRTypeID *)hashTableStartDo(typeIDTable, &hashTableState);

			while (NULL != entry) {
				if (entry->isEvent && (NULL != entry->eventClass)) {
					eventCount += 1;
				}
				entry = (J9JFRTypeID *)hashTableNextDo(&hashTableState);
			}
		}
		classLoader = vmFuncs->allClassLoadersNextDo(&walkState);
	}
	vmFuncs->allClassLoadersEndDo(&walkState);

	/* Get the Class class and create Class[] array class. */
	J9Class *javaLangClass = J9VMJAVALANGCLASS_OR_NULL(vm);
	UDATA arrayIndex = 0;
	j9array_t classArray = NULL;

	J9Class *classArrayClass = javaLangClass->arrayClass;
	if (NULL == classArrayClass) {
		J9ROMArrayClass *arrayOfObjectsROMClass = (J9ROMArrayClass*)J9ROMIMAGEHEADER_FIRSTCLASS(vm->arrayROMClasses);
		classArrayClass = vmFuncs->internalCreateArrayClass(currentThread, arrayOfObjectsROMClass, javaLangClass);
		if (NULL == classArrayClass) {
			goto done;
		}
	}

	/* Allocate the Class[] array. */
	classArray = (j9array_t)mmFuncs->J9AllocateIndexableObject(
		currentThread, classArrayClass, (U_32)eventCount, J9_GC_ALLOCATE_OBJECT_NON_INSTRUMENTABLE);
	if (NULL == classArray) {
		vmFuncs->setNativeOutOfMemoryError(currentThread, 0, 0);
		goto done;
	}

	/* Second pass: populate the array with event classes from all classloaders */
	classLoader = vmFuncs->allClassLoadersStartDo(&walkState, vm, 0);

	while (NULL != classLoader) {
		J9HashTable *typeIDTable = classLoader->typeIDs;
		if (NULL != typeIDTable) {
			J9HashTableState hashTableState = {0};
			J9JFRTypeID *entry = (J9JFRTypeID *)hashTableStartDo(typeIDTable, &hashTableState);

			while (NULL != entry) {
				if (entry->isEvent && (NULL != entry->eventClass)) {
					/* Use the stored eventClass pointer directly */
					j9object_t classObject = J9VM_J9CLASS_TO_HEAPCLASS(entry->eventClass);
					J9JAVAARRAYOFOBJECT_STORE(currentThread, classArray, arrayIndex, classObject);
					arrayIndex += 1;
				}
				entry = (J9JFRTypeID *)hashTableNextDo(&hashTableState);
			}
		}
		classLoader = vmFuncs->allClassLoadersNextDo(&walkState);
	}
	vmFuncs->allClassLoadersEndDo(&walkState);

	/* Convert array to list and create local ref */
	result = vmFuncs->j9jni_createLocalRef(env, vmFuncs->jvmUpcallTransformArrayToList(currentThread, (j9object_t)classArray));

done:
	omrthread_monitor_exit(vm->jfrState.typeIDMonitor);
	vmFuncs->internalExitVMToJNI(currentThread);

	return result;
}

jlong JNICALL
Java_jdk_jfr_internal_JVM_getUnloadedEventClassCount(JNIEnv *env, jobject obj)
{
	// TODO: implementation
	return 0;
}

jlong JNICALL
Java_jdk_jfr_internal_JVM_getClassId(JNIEnv *env, jclass clazz, jclass targetClass)
{
	J9VMThread *currentThread = (J9VMThread*) env;
	J9JavaVM *vm = currentThread->javaVM;
	J9InternalVMFunctions *vmFuncs = vm->internalVMFunctions;
	jlong classID = 0;

	vmFuncs->internalEnterVMFromJNI(currentThread);
	j9object_t classObject = J9_JNI_UNWRAP_REFERENCE(targetClass);
	J9Class *targetClazz = J9OBJECT_CLAZZ(currentThread, classObject);
	classID = (jlong)targetClazz->classID;
	vmFuncs->internalExitVMToJNI(currentThread);

	return classID;
}

jstring JNICALL
Java_jdk_jfr_internal_JVM_getPid(JNIEnv *env, jobject obj)
{
	J9VMThread *currentThread = (J9VMThread*) env;
	J9JavaVM *vm = currentThread->javaVM;
	J9InternalVMFunctions *vmFuncs = vm->internalVMFunctions;
	jstring result = NULL;
	U_8 pidBuffer[32];
	UDATA pidLen = 0;

	PORT_ACCESS_FROM_JAVAVM(vm);

	pidLen = j9str_printf((char*) pidBuffer, sizeof(pidBuffer), "%zu", vm->j9ras->pid);

	vmFuncs->internalEnterVMFromJNI(currentThread);
	j9object_t stringObj = vm->memoryManagerFunctions->j9gc_createJavaLangString(
		currentThread, pidBuffer, pidLen, 0);
	result = (jstring) vmFuncs->j9jni_createLocalRef(env, stringObj);
	vmFuncs->internalExitVMToJNI(currentThread);

	return result;
}

jlong JNICALL
Java_jdk_jfr_internal_JVM_getStackTraceId(JNIEnv *env, jobject obj, jint skipCount)
{
	J9VMThread *currentThread = (J9VMThread*) env;
	J9JavaVM *vm = currentThread->javaVM;
	J9InternalVMFunctions *vmFuncs = vm->internalVMFunctions;
	jlong stackTraceID = 0;

	vmFuncs->internalEnterVMFromJNI(currentThread);
	stackTraceID = (jlong)vmFuncs->emitStackTrace(currentThread, skipCount);
	vmFuncs->internalExitVMToJNI(currentThread);

	return stackTraceID;
}

jlong JNICALL
Java_jdk_jfr_internal_JVM_getThreadId(JNIEnv *env, jobject obj, jobject thread)
{
	J9VMThread *currentThread = (J9VMThread*) env;
	J9JavaVM *vm = currentThread->javaVM;
	J9InternalVMFunctions *vmFuncs = vm->internalVMFunctions;
	jlong threadID = 0;

	vmFuncs->internalEnterVMFromJNI(currentThread);
	j9object_t threadObject = J9_JNI_UNWRAP_REFERENCE(thread);
	J9VMThread *targetThread = J9VMJAVALANGTHREAD_THREADREF(currentThread, threadObject);
	threadID = vmFuncs->getThreadTID(currentThread, targetThread);
	vmFuncs->internalExitVMToJNI(currentThread);

	return threadID;
}

jlong JNICALL
Java_jdk_jfr_internal_JVM_getTicksFrequency(JNIEnv *env, jobject obj)
{
	// TODO: implementation
	return 0;
}

#define STRNCAT_TAGSTRING(firstTag, cursor, bufferEnd, tagString) \
		do { \
			const char *tagTemp = (tagString); \
			if (!(firstTag) && ((cursor) < (bufferEnd))) { \
				*(cursor)++ = ','; \
			} \
			while (('\0' != *tagTemp) && ((cursor) < (bufferEnd))) { \
				*(cursor)++ = *tagTemp++; \
			} \
			(firstTag) = false; \
		} while (0)

/**
 * Build JFR log tag string separated by ','.
 * A few examples:
 * JFRCOMBINATION_JFR -> jfr
 * JFRCOMBINATION_JFR_EVENT -> jfr,event
 * JFRCOMBINATION_JFR_SYSTEM_PARSER -> jfr,system,parser
 *
 * @param jfrLogTagCombination[in] one of JFRLogTagCombination
 * @param buffer[in] the buffer pointer
 * @param bufferSize[in] the buffer size which is sufficent
 */
static void
buildJFRLogTagString(jint jfrLogTagCombination, char *buffer, size_t bufferSize)
{
	char *cursor = buffer;
	/* Reserve space for the NULL terminator. */
	char *bufferEnd = buffer + bufferSize - 1;
	bool firstTag = true;

	/* Check each tag in order according to j9nonbuilder.h/JFRLogTag, and append if present. */
	if (J9_ARE_ANY_BITS_SET(jfrLogTagCombination, JFRTAG_JFR)) {
		STRNCAT_TAGSTRING(firstTag, cursor, bufferEnd, JFRLOGTAG_STRING_JFR);
	}
	if (J9_ARE_ANY_BITS_SET(jfrLogTagCombination, JFRTAG_SYSTEM)) {
		STRNCAT_TAGSTRING(firstTag, cursor, bufferEnd, JFRLOGTAG_STRING_SYSTEM);
	}
	if (J9_ARE_ANY_BITS_SET(jfrLogTagCombination, JFRTAG_EVENT)) {
		STRNCAT_TAGSTRING(firstTag, cursor, bufferEnd, JFRLOGTAG_STRING_EVENT);
	}
	if (J9_ARE_ANY_BITS_SET(jfrLogTagCombination, JFRTAG_SETTING)) {
		STRNCAT_TAGSTRING(firstTag, cursor, bufferEnd, JFRLOGTAG_STRING_SETTING);
	}
	if (J9_ARE_ANY_BITS_SET(jfrLogTagCombination, JFRTAG_BYTECODE)) {
		STRNCAT_TAGSTRING(firstTag, cursor, bufferEnd, JFRLOGTAG_STRING_BYTECODE);
	}
	if (J9_ARE_ANY_BITS_SET(jfrLogTagCombination, JFRTAG_PARSER)) {
		STRNCAT_TAGSTRING(firstTag, cursor, bufferEnd, JFRLOGTAG_STRING_PARSER);
	}
	if (J9_ARE_ANY_BITS_SET(jfrLogTagCombination, JFRTAG_METADATA)) {
		STRNCAT_TAGSTRING(firstTag, cursor, bufferEnd, JFRLOGTAG_STRING_METADATA);
	}
	if (J9_ARE_ANY_BITS_SET(jfrLogTagCombination, JFRTAG_STREAMING)) {
		STRNCAT_TAGSTRING(firstTag, cursor, bufferEnd, JFRLOGTAG_STRING_STREAMING);
	}
	if (J9_ARE_ANY_BITS_SET(jfrLogTagCombination, JFRTAG_THROTTLE)) {
		STRNCAT_TAGSTRING(firstTag, cursor, bufferEnd, JFRLOGTAG_STRING_THROTTLE);
	}
	if (J9_ARE_ANY_BITS_SET(jfrLogTagCombination, JFRTAG_DCMD)) {
		STRNCAT_TAGSTRING(firstTag, cursor, bufferEnd, JFRLOGTAG_STRING_DCMD);
	}
	if (J9_ARE_ANY_BITS_SET(jfrLogTagCombination, JFRTAG_START)) {
		STRNCAT_TAGSTRING(firstTag, cursor, bufferEnd, JFRLOGTAG_STRING_START);
	}
	*cursor = '\0';
}

/**
 * Log JFR utf8Message according to jfrLogTagCombination and level.
 *
 * @param currentThread[in] current J9VMThread
 * @param jfrLogTagCombination[in] one of JFRLogTagCombination
 * @param level[in] one of JFRLogLevel
 * @param utf8Message[in] a NULL terminated string containing the log message
 */
static void
logJFRMessageHelper(J9VMThread *currentThread, jint jfrLogTagCombination, jint level, const char *utf8Message)
{
	if (currentThread->javaVM->jfrState.jfrLogEnabled) {
		PORT_ACCESS_FROM_VMC(currentThread);
		const JFRState &jfrState = currentThread->javaVM->jfrState;
		char logTagBuffer[JFR_STRING_BUFFER_SIZE];
		const char *jfrLogLevelString = jfrLogLevelLookup(level);

		Trc_JCL_JFRLOG_incoming(currentThread, jfrLogTagCombination, level, utf8Message);
		buildJFRLogTagString(jfrLogTagCombination, logTagBuffer, sizeof(logTagBuffer));
		UDATA logMsgSize = j9str_printf(NULL, 0, "[%s][%s] %s\n", jfrLogLevelString, logTagBuffer, utf8Message);
		char *logMsg = (char *)j9mem_allocate_memory(logMsgSize, J9MEM_CATEGORY_JFR);
		if (NULL == logMsg) {
			currentThread->javaVM->internalVMFunctions->setNativeOutOfMemoryError(currentThread, 0, 0);
		} else {
			j9str_printf(logMsg, logMsgSize, "[%s][%s] %s\n", jfrLogLevelString, logTagBuffer, utf8Message);
			IDATA logMsgLength = (IDATA)logMsgSize - 1;
			Trc_JCL_JFRLOG_generated(currentThread, logMsgLength, logMsg);

			switch (jfrState.jfrLogOutput) {
			case JFROUTPUT_STDOUT:
				j9file_printf(J9PORT_TTY_OUT, "%s", logMsg);
				break;
			case JFROUTPUT_STDERR:
				j9tty_printf(PORTLIB, "%s", logMsg);
				break;
			case JFROUTPUT_FILE:
				{
					IDATA written = j9file_write(jfrState.logFileDescriptor, logMsg, logMsgLength);
					if (logMsgLength != written) {
						/* Ignore log file writing error. */
						Trc_JCL_JFRLOG_fileWrite_error(currentThread, logMsgLength, written);
					}
				}
				break;
			default:
				Assert_JCL_unreachable();
				break;
			}
			j9mem_free_memory(logMsg);
		}
	}
}

/**
 * Log JFR stringMessage according to jfrLogTagCombination and level.
 *
 * @param currentThread[in] current J9VMThread
 * @param jfrLogTagCombination[in] one of JFRLogTagCombination
 * @param level[in] one of JFRLogLevel
 * @param stringMessage[in] a j9object_t string containing the log message
 */
static void
logJFRMessage(J9VMThread *currentThread, jint jfrLogTagCombination, jint level, j9object_t stringMessage)
{
	if (currentThread->javaVM->jfrState.jfrLogEnabled) {
		J9InternalVMFunctions *vmFuncs = currentThread->javaVM->internalVMFunctions;
		char buf[JFR_STRING_BUFFER_SIZE];
		UDATA utf8Length = 0;

		char *utf8Message = vmFuncs->copyStringToUTF8WithMemAlloc(
				currentThread, stringMessage, J9_STR_NULL_TERMINATE_RESULT,
				"", 0, buf, sizeof(buf), &utf8Length);
		if (NULL == utf8Message) {
			vmFuncs->setNativeOutOfMemoryError(currentThread, 0, 0);
		} else {
			logJFRMessageHelper(currentThread, jfrLogTagCombination, level, utf8Message);
			if (buf != utf8Message) {
				PORT_ACCESS_FROM_VMC(currentThread);
				j9mem_free_memory(utf8Message);
			}
		}
	}
}

void JNICALL
Java_jdk_jfr_internal_JVM_log(JNIEnv *env, jclass clazz, jint tagSetId, jint level, jstring message)
{
	J9VMThread *currentThread = (J9VMThread*) env;
	J9JavaVM *vm = currentThread->javaVM;
	J9InternalVMFunctions *vmFuncs = vm->internalVMFunctions;

	vmFuncs->internalEnterVMFromJNI(currentThread);

	if (NULL == message) {
		vmFuncs->setCurrentException(currentThread, J9VMCONSTANTPOOL_JAVALANGNULLPOINTEREXCEPTION, NULL);
	} else {
		j9object_t stringMessage = J9_JNI_UNWRAP_REFERENCE(message);
		logJFRMessage(currentThread, jfrLogTagLookup(tagSetId), level, stringMessage);
	}

	vmFuncs->internalExitVMToJNI(currentThread);
}

#if JAVA_SPEC_VERSION >= 17
void JNICALL
Java_jdk_jfr_internal_JVM_logEvent(JNIEnv *env, jclass clazz, jint level, jobjectArray lines, jboolean system)
{
	J9VMThread *currentThread = (J9VMThread*) env;
	J9JavaVM *vm = currentThread->javaVM;
	J9InternalVMFunctions *vmFuncs = vm->internalVMFunctions;

	vmFuncs->internalEnterVMFromJNI(currentThread);

	if (NULL == lines) {
		vmFuncs->setCurrentException(currentThread, J9VMCONSTANTPOOL_JAVALANGNULLPOINTEREXCEPTION, NULL);
	} else {
		j9object_t stringArray = J9_JNI_UNWRAP_REFERENCE(lines);
		U_32 numOfLines = J9INDEXABLEOBJECT_SIZE(currentThread, stringArray);
		/* This matches jdk.jfr.internal.JVM.logEvent(). */
		JFRLogTagCombination logTagCombination = system ? JFRCOMBINATION_JFR_SYSTEM_EVENT : JFRCOMBINATION_JFR_EVENT;

		for (U_32 i = 0; i < numOfLines; i++) {
			logJFRMessage(currentThread, logTagCombination, level, J9JAVAARRAYOFOBJECT_LOAD(currentThread, stringArray, i));
		}
	}

	vmFuncs->internalExitVMToJNI(currentThread);
}
#endif /* JAVA_SPEC_VERSION >= 17 */

void JNICALL
Java_jdk_jfr_internal_JVM_subscribeLogLevel(JNIEnv *env, jclass clazz, jobject lt, jint tagSetId)
{
	J9VMThread *currentThread = (J9VMThread*) env;
	J9JavaVM *vm = currentThread->javaVM;
	J9InternalVMFunctions *vmFuncs = vm->internalVMFunctions;

	vmFuncs->internalEnterVMFromJNI(currentThread);

	j9object_t logTagInstance = J9_JNI_UNWRAP_REFERENCE(lt);
	J9Class *loggerClass = J9OBJECT_CLAZZ(currentThread, logTagInstance);
	IDATA tagSetLevelOffset = VM_VMHelpers::findinstanceFieldOffset(currentThread, loggerClass, "tagSetLevel", "I");

	if (-1 != tagSetLevelOffset) {
		MM_ObjectAccessBarrierAPI objectAccessBarrier = MM_ObjectAccessBarrierAPI(currentThread);

		IDATA idOffset = VM_VMHelpers::findinstanceFieldOffset(currentThread, loggerClass, "id", "I");
		if (-1 != idOffset) {
			I_32 logTagID = objectAccessBarrier.inlineMixedObjectReadI32(currentThread, logTagInstance, idOffset, FALSE);
			I_32 defaultLevel = (I_32)vm->jfrState.jfrLogTagSet[logTagID];
			Trc_JCL_JFRLOG_subscribeLogLevel(currentThread, logTagInstance, tagSetLevelOffset, idOffset, logTagID, defaultLevel);
			objectAccessBarrier.inlineMixedObjectStoreI32(currentThread, logTagInstance, tagSetLevelOffset, defaultLevel, TRUE);
		} else {
			vmFuncs->setCurrentException(currentThread, J9VMCONSTANTPOOL_JAVALANGINTERNALERROR, NULL);
		}
	} else {
		vmFuncs->setCurrentException(currentThread, J9VMCONSTANTPOOL_JAVALANGINTERNALERROR, NULL);
	}

	vmFuncs->internalExitVMToJNI(currentThread);
}

void JNICALL
Java_jdk_jfr_internal_JVM_retransformClasses(JNIEnv *env, jobject obj, jobjectArray classes)
{
	J9VMThread *currentThread = (J9VMThread *)env;
	J9JavaVM *vm = currentThread->javaVM;
	J9InternalVMFunctions *vmFuncs = vm->internalVMFunctions;
	PORT_ACCESS_FROM_JAVAVM(vm);
	jvmtiEnv *jvmtiAgent = vm->jfrState.jvmtiAgent;
	jclass buf[JFR_CLASS_BUFFER_SIZE];
	jsize arrayLength = env->GetArrayLength(classes);
	jclass *classesPtr = buf;

	if (arrayLength > (jsize)(sizeof(buf)/sizeof(jclass))) {
		classesPtr = (jclass *)j9mem_allocate_memory(arrayLength * sizeof(jclass), J9MEM_CATEGORY_JFR);
		if (NULL == classesPtr) {
			vmFuncs->internalEnterVMFromJNI(currentThread);
			vmFuncs->setNativeOutOfMemoryError(currentThread, 0, 0);
			vmFuncs->internalExitVMToJNI(currentThread);
			goto done;
		}
	}

	for (jsize i = 0; i < arrayLength; i++) {
		classesPtr[i] = (jclass)env->GetObjectArrayElement(classes, i);
	}

	if (JVMTI_ERROR_NONE != jvmtiAgent->SetEventNotificationMode(JVMTI_ENABLE, JVMTI_EVENT_CLASS_FILE_LOAD_HOOK, NULL)) {
		throwNewInternalError(env, (char *)"Unable to retransform JFR event classes.");
		goto done;
	}

	if (JVMTI_ERROR_NONE != jvmtiAgent->RetransformClasses(arrayLength, classesPtr)) {
		throwNewInternalError(env, (char *)"Unable to retransform JFR event classes.");
	}

	if (JVMTI_ERROR_NONE != jvmtiAgent->SetEventNotificationMode(JVMTI_DISABLE, JVMTI_EVENT_CLASS_FILE_LOAD_HOOK, NULL)) {
		throwNewInternalError(env, (char *)"Unable to retransform JFR event classes.");
		goto done;
	}

done:
	if (classesPtr != buf) {
		j9mem_free_memory(classesPtr);
	}
}

void JNICALL
Java_jdk_jfr_internal_JVM_setEnabled(JNIEnv *env, jobject obj, jlong eventTypeId, jboolean enabled)
{
	J9VMThread *currentThread = (J9VMThread *)env;
	J9JavaVM *vm = currentThread->javaVM;
	if ((NULL != vm->jfrState.jfrEventEnabledFlags)
		&& (0 <= eventTypeId)
		&& (eventTypeId < vm->jfrState.jfrEventEnabledFlagsSize)
	) {
		vm->jfrState.jfrEventEnabledFlags[(UDATA)eventTypeId] = enabled ? 1 : 0;
	}
}

void JNICALL
Java_jdk_jfr_internal_JVM_setFileNotification(JNIEnv *env, jobject obj, jlong delta)
{
	// TODO: implementation
}

void JNICALL
Java_jdk_jfr_internal_JVM_setGlobalBufferCount(JNIEnv *env, jobject obj, jlong count)
{
	// TODO: implementation
}

void JNICALL
Java_jdk_jfr_internal_JVM_setGlobalBufferSize(JNIEnv *env, jobject obj, jlong size)
{
	// TODO: implementation
}

void JNICALL
Java_jdk_jfr_internal_JVM_setMemorySize(JNIEnv *env, jobject obj, jlong size)
{
	// TODO: implementation
}

void JNICALL
Java_jdk_jfr_internal_JVM_setOutput(JNIEnv *env, jobject obj, jstring file)
{
	J9VMThread *currentThread = (J9VMThread *)env;
	J9JavaVM *vm = currentThread->javaVM;
	J9InternalVMFunctions *vmFuncs = vm->internalVMFunctions;

	vmFuncs->internalEnterVMFromJNI(currentThread);
	vmFuncs->acquireExclusiveVMAccess(currentThread);
	BOOLEAN isRecordingStarted = vm->jfrState.isStarted;
	BOOLEAN hasCurrentFile = (NULL != vm->jfrState.jfrFileName);
	/* Complete the current file's chunk before it is replaced or closed. */
	if (isRecordingStarted && hasCurrentFile) {
		vmFuncs->jfrDump(currentThread, TRUE);
	}
	if (NULL != file) {
		j9object_t fileNameObject = J9_JNI_UNWRAP_REFERENCE(file);
		char *fileName = vmFuncs->copyStringToUTF8WithMemAlloc(currentThread, fileNameObject, J9_STR_NULL_TERMINATE_RESULT, "", 0, NULL, 0, NULL);
		if (NULL == fileName) {
			vmFuncs->setNativeOutOfMemoryError(currentThread, 0, 0);
		} else {
			vmFuncs->setJFRRecordingFileName(vm, fileName);
		}
	} else {
		vmFuncs->setJFRRecordingFileName(vm, NULL);
	}
	/* Recording has no current file and a new file is set: This happens when a
	 * disk recording starts while only in-memory recordings are running, or when
	 * the last in-memory recording stops with a destination. In both cases write
	 * the in-memory data to the new file and keep the chunk open; it is completed
	 * later by setOutput() or endRecording().
	 */
	if (isRecordingStarted && !hasCurrentFile && (NULL != vm->jfrState.jfrFileName)) {
		vmFuncs->jfrDump(currentThread, FALSE);
	}
	vmFuncs->releaseExclusiveVMAccess(currentThread);
	vmFuncs->internalExitVMToJNI(currentThread);
}

void JNICALL
Java_jdk_jfr_internal_JVM_setForceInstrumentation(JNIEnv *env, jobject obj, jboolean force)
{
	// TODO: implementation
}

void JNICALL
Java_jdk_jfr_internal_JVM_setCompressedIntegers(JNIEnv *env, jobject obj, jboolean compressed)
{
	// TODO: implementation
}

void JNICALL
Java_jdk_jfr_internal_JVM_setStackDepth(JNIEnv *env, jobject obj, jint depth)
{
	// TODO: implementation
}

void JNICALL
Java_jdk_jfr_internal_JVM_setStackTraceEnabled(JNIEnv *env, jobject obj, jlong eventTypeId, jboolean enabled)
{
	// TODO: implementation
}

void JNICALL
Java_jdk_jfr_internal_JVM_setThreadBufferSize(JNIEnv *env, jobject obj, jlong size)
{
	// TODO: implementation
}

jboolean JNICALL
Java_jdk_jfr_internal_JVM_setThreshold(JNIEnv *env, jobject obj, jlong eventTypeId, jlong ticks)
{
	// TODO: implementation
	return JNI_FALSE;
}

void JNICALL
Java_jdk_jfr_internal_JVM_storeMetadataDescriptor(JNIEnv *env, jobject obj, jbyteArray bytes)
{
	J9VMThread *currentThread = (J9VMThread *)env;
	J9JavaVM *vm = currentThread->javaVM;
	J9InternalVMFunctions *vmFuncs = vm->internalVMFunctions;
	PORT_ACCESS_FROM_JAVAVM(vm);

	vmFuncs->internalEnterVMFromJNI(currentThread);
	jsize len = env->GetArrayLength(bytes);
	if ((NULL == vm->jfrState.metaDataBlobFile) || ((UDATA)len > vm->jfrState.metaDataBlobFileSize)) {
		if (NULL != vm->jfrState.metaDataBlobFile) {
			j9mem_free_memory(vm->jfrState.metaDataBlobFile);
		}
		vm->jfrState.metaDataBlobFile = (U_8 *)j9mem_allocate_memory(len * sizeof(jbyte), J9MEM_CATEGORY_JFR);
		if (NULL == vm->jfrState.metaDataBlobFile) {
			vmFuncs->setNativeOutOfMemoryError(currentThread, 0, 0);
			goto done;
		}
	}
	VM_ArrayCopyHelpers::memcpyFromArray(
			currentThread, J9_JNI_UNWRAP_REFERENCE(bytes), 0, len, vm->jfrState.metaDataBlobFile);
	vm->jfrState.metaDataBlobFileSize = (UDATA)len;
	vm->jfrState.metadataID += 1;

done:
	vmFuncs->internalExitVMToJNI(currentThread);
}

jboolean JNICALL
Java_jdk_jfr_internal_JVM_getAllowedToDoEventRetransforms(JNIEnv *env, jobject obj)
{
	return JNI_TRUE;
}

static void JNICALL
jfrClassFileLoadHook(jvmtiEnv *jvmtiEnv,
            JNIEnv *jniEnv,
            jclass classBeingRedefined,
            jobject loader,
            const char *name,
            jobject protectionDomain,
            jint classDataLen,
            const unsigned char *classData,
            jint *newClassDataLen,
            unsigned char **newClassData)
{
	J9VMThread *currentThread = (J9VMThread *)jniEnv;
	J9JavaVM *vm = currentThread->javaVM;
	J9InternalVMFunctions *vmFuncs = vm->internalVMFunctions;

	vmFuncs->internalEnterVMFromJNI(currentThread);
	vmFuncs->jvmUpcallsOnRetransform(jvmtiEnv, jniEnv, classBeingRedefined, loader, name, protectionDomain, classDataLen, classData, newClassDataLen, newClassData);
	vmFuncs->internalExitVMToJNI(currentThread);
}

static bool
setupJFRAgent(JNIEnv *env)
{
	bool result = true;
	J9VMThread *currentThread = (J9VMThread *)env;
	J9JavaVM *vm = currentThread->javaVM;
	jvmtiCapabilities capabilities;
	jvmtiEventCallbacks callbacks;
	JavaVM *jniVM = NULL;
	jvmtiEnv *jvmtiAgent = NULL;

	if (NULL != vm->jfrState.jvmtiAgent) {
		goto done;
	}

	env->GetJavaVM(&jniVM);

	if (NULL == jniVM) {
		result = false;
		goto done;
	}

	if (JNI_ERR == jniVM->GetEnv((void **)&jvmtiAgent, JVMTI_VERSION_1_2)) {
		result = false;
		goto done;
	}

	vm->jfrState.jvmtiAgent = jvmtiAgent;

	memset(&capabilities, 0, sizeof(capabilities));
	capabilities.can_retransform_classes = 1;

	if (JVMTI_ERROR_NONE != jvmtiAgent->AddCapabilities(&capabilities)) {
		result = false;
		goto disposeEnv;
	}

	memset(&callbacks, 0, sizeof(callbacks));
	callbacks.ClassFileLoadHook = &jfrClassFileLoadHook;

	if (JVMTI_ERROR_NONE != jvmtiAgent->SetEventCallbacks(&callbacks, sizeof(jvmtiEventCallbacks))) {
		result = false;
		goto disposeEnv;
	}

done:
	return result;

disposeEnv:
	if (NULL != vm->jfrState.jvmtiAgent) {
		vm->jfrState.jvmtiAgent->DisposeEnvironment();
		vm->jfrState.jvmtiAgent = NULL;
	}
	goto done;
}

jboolean JNICALL
Java_jdk_jfr_internal_JVM_createJFR(JNIEnv *env, jobject obj, jboolean simulateFailure)
{
	jboolean rc = JNI_TRUE;
	J9VMThread *currentThread = (J9VMThread *)env;
	J9JavaVM *vm = currentThread->javaVM;
	J9InternalVMFunctions *vmFuncs = vm->internalVMFunctions;

	if (simulateFailure) {
		rc = JNI_FALSE;
		throwNewIllegalStateException(env, (char *)"Unable to start Jfr");
		goto done;
	}

	if (!setupJFRAgent(env)) {
		rc = JNI_FALSE;
		throwNewIllegalStateException(env, (char *)"Unable to setup JFR agent");
		goto done;
	}

	vmFuncs->internalEnterVMFromJNI(currentThread);
	if (JNI_OK != vmFuncs->initializeJFR(vm)) {
		rc = JNI_FALSE;
		vmFuncs->setCurrentException(currentThread, J9VMCONSTANTPOOL_JAVALANGINTERNALERROR, NULL);
		goto exit;
	}

	if (!vmFuncs->setupChunkMonitor(currentThread)) {
		rc = JNI_FALSE;
		vmFuncs->setNativeOutOfMemoryError(currentThread, 0, 0);
		goto exit;
	}

exit:
	vmFuncs->internalExitVMToJNI(currentThread);

done:
	return rc;
}

jboolean JNICALL
Java_jdk_jfr_internal_JVM_destroyJFR(JNIEnv *env, jobject obj)
{
	jboolean rc = JNI_TRUE;
	J9VMThread *currentThread = (J9VMThread*) env;
	J9JavaVM *vm = currentThread->javaVM;
	J9InternalVMFunctions *vmFuncs = vm->internalVMFunctions;

	if (NULL != vm->jfrState.jvmtiAgent) {
		vm->jfrState.jvmtiAgent->DisposeEnvironment();
		vm->jfrState.jvmtiAgent = NULL;
	}

	vmFuncs->internalEnterVMFromJNI(currentThread);
	vmFuncs->tearDownJFR(vm);
	vmFuncs->internalExitVMToJNI(currentThread);

	return rc;
}

jboolean JNICALL
Java_jdk_jfr_internal_JVM_isAvailable(JNIEnv *env, jobject obj)
{
	return Java_com_ibm_oti_vm_VM_isJFRV2SupportEnabled(env, NULL) && Java_com_ibm_oti_vm_VM_isJFREnabled(env, NULL)
				? JNI_TRUE
				: JNI_FALSE;
}

jdouble JNICALL
Java_jdk_jfr_internal_JVM_getTimeConversionFactor(JNIEnv *env, jobject obj)
{
	return 1.0;
}

jlong JNICALL
#if JAVA_SPEC_VERSION == 11
Java_jdk_jfr_internal_JVM_getTypeId(JNIEnv *env, jobject obj, jclass clazz)
#else /* JAVA_SPEC_VERSION == 11 */
Java_jdk_jfr_internal_JVM_getTypeId__Ljava_lang_Class_2(JNIEnv *env, jobject obj, jclass clazz)
#endif /* JAVA_SPEC_VERSION == 11 */
{
	J9VMThread *currentThread = (J9VMThread *)env;
	J9JavaVM *vm = currentThread->javaVM;
	J9InternalVMFunctions *vmFuncs = vm->internalVMFunctions;
	jlong result = -1;

	if (J9_ARE_ALL_BITS_SET(vm->extendedRuntimeFlags3, J9_EXTENDED_RUNTIME3_JFR_V2_SUPPORT)) {
		vmFuncs->internalEnterVMFromJNI(currentThread);

		j9object_t classObject = J9_JNI_UNWRAP_REFERENCE(clazz);
		J9Class *ramClass = J9VMJAVALANGCLASS_VMREF(currentThread, classObject);

		result = vmFuncs->getTypeId(currentThread, ramClass);

		vmFuncs->internalExitVMToJNI(currentThread);
	}

	return result;
}

jobject JNICALL
Java_jdk_jfr_internal_JVM_getEventWriter(JNIEnv *env, jclass clazz)
{
	J9VMThread *currentThread = (J9VMThread *)env;

	return currentThread->eventWriterRef;
}

jobject JNICALL
Java_jdk_jfr_internal_JVM_newEventWriter(JNIEnv *env, jclass clazz)
{
	J9VMThread *currentThread = (J9VMThread *)env;
	J9JavaVM *vm = currentThread->javaVM;
	J9InternalVMFunctions *vmFuncs = vm->internalVMFunctions;
	jobject eventWriterRef = currentThread->eventWriterRef;

	if (NULL == eventWriterRef) {
		vmFuncs->internalEnterVMFromJNI(currentThread);
		eventWriterRef = vmFuncs->createNewEventWriter(currentThread);
		currentThread->eventWriterRef = eventWriterRef;
		vmFuncs->internalExitVMToJNI(currentThread);
	}

	return eventWriterRef;
}

void JNICALL
#if JAVA_SPEC_VERSION == 11
Java_jdk_jfr_internal_JVM_flush(JNIEnv *env, jclass clazz, jobject writer, jint uncommittedSize, jint requestedSize)
#elif JAVA_SPEC_VERSION == 17 /* JAVA_SPEC_VERSION == 11 */
Java_jdk_jfr_internal_JVM_flush__Ljdk_jfr_internal_EventWriter_2II(JNIEnv *env, jclass clazz, jobject writer, jint uncommittedSize, jint requestedSize)
#else /* JAVA_SPEC_VERSION == 17 */
Java_jdk_jfr_internal_JVM_flush__Ljdk_jfr_internal_event_EventWriter_2II(JNIEnv *env, jclass clazz, jobject writer, jint uncommittedSize, jint requestedSize)
#endif /* JAVA_SPEC_VERSION == 11 */
{
	J9VMThread *currentThread = (J9VMThread *)env;
	J9JavaVM *vm = currentThread->javaVM;
	J9InternalVMFunctions *vmFuncs = vm->internalVMFunctions;

	vmFuncs->internalEnterVMFromJNI(currentThread);
	vmFuncs->flushJavaJFRBuffer(currentThread, writer, uncommittedSize, requestedSize);
	vmFuncs->internalExitVMToJNI(currentThread);
}

void JNICALL
Java_jdk_jfr_internal_JVM_setRepositoryLocation(JNIEnv *env, jobject obj, jstring dirText)
{
	// TODO: implementation
}

void JNICALL
Java_jdk_jfr_internal_JVM_abort(JNIEnv *env, jobject obj, jstring errorMsg)
{
	// TODO: implementation
}

jboolean JNICALL
Java_jdk_jfr_internal_JVM_addStringConstant(JNIEnv *env, jclass clazz, jlong id, jstring s)
{
	// TODO: implementation
	return JNI_FALSE;
}

void JNICALL
Java_jdk_jfr_internal_JVM_uncaughtException(JNIEnv *env, jobject obj, jobject thread, jobject t)
{
	// TODO: implementation
}

jboolean JNICALL
Java_jdk_jfr_internal_JVM_setCutoff(JNIEnv *env, jobject obj, jlong eventTypeId, jlong cutoffTicks)
{
	// TODO: implementation
	return JNI_FALSE;
}

void JNICALL
Java_jdk_jfr_internal_JVM_emitOldObjectSamples(JNIEnv *env, jobject obj, jlong cutoff, jboolean emitAll)
{
	// TODO: implementation
}

jboolean JNICALL
Java_jdk_jfr_internal_JVM_shouldRotateDisk(JNIEnv *env, jobject obj)
{
	J9JavaVM *vm = ((J9VMThread *)env)->javaVM;
	jboolean result = JNI_FALSE;

	/* Only report a rotation request when a file is set. */
	if (NULL != vm->jfrState.jfrFileName) {
		result = vm->jfrState.shouldRotateDisk;
	}
	return result;
}

} /* extern "C" */
