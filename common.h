/* Things the sensor and the monitor must agree on. Shared by all steps. */
#ifndef CODELAB_COMMON_H
#define CODELAB_COMMON_H

#include <stdint.h>
#include <sys/iomsg.h>

/* The monitor registers this name; the sensor uses it to find the monitor. */
#define MONITOR_NAME "codelab_monitor"

/* Our own message types. They sit above _IO_MAX, the range QNX uses for
 * its own messages (such as the _IO_CONNECT that name_open() sends). */
#define MSG_READING (_IO_MAX + 1)  /* a new reading */
#define MSG_BYE     (_IO_MAX + 2)  /* "I am stopping on purpose" (step 2+) */

/* Sensor -> monitor. The type must be the first field, so the monitor can
 * look at it before it knows which kind of message arrived. */
typedef struct {
    uint16_t type;    /* MSG_READING */
    uint16_t value;   /* the reading itself, e.g. a heart rate */
    uint32_t number;  /* 1, 2, 3, ... */
} reading_msg_t;

/* Monitor -> sensor, sent back with MsgReply(). */
typedef struct {
    uint32_t total;   /* how many readings the monitor has received so far */
} reading_reply_t;

#endif
