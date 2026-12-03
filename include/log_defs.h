#ifndef LOG_DEF_H
#define LOG_DEF_H
#include "common.h"

typedef enum {
	LOGIN_FAIL,
	FILE_OPEN,
	FILE_DELETE,
	PROCESS_START,
	PROCESS_CRASH,
	DEBUG_MESSAGE,
	EVENT_COUNT
} event_id_t;

static const level_t event_levels[EVENT_COUNT] = {
	[LOGIN_FAIL] = LVL_WARN,
	[FILE_OPEN] = LVL_INFO,
	[FILE_DELETE] = LVL_WARN,
	[PROCESS_START] = LVL_INFO,
	[PROCESS_CRASH] = LVL_ERROR,
	[DEBUG_MESSAGE] = LVL_DEBUG,
	
};

static const char *event_formats[EVENT_COUNT] = {
	[LOGIN_FAIL] = "user %s failed login",
	[FILE_OPEN] = "file %s opened",
	[FILE_DELETE] = "file %s deleted",
	[PROCESS_START] = "process %s started",
	[PROCESS_CRASH] = "process %s crashed with code %d",
	[DEBUG_MESSAGE] = "debug information: %s",
	
};

#endif