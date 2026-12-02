/* Step 3 monitor: also notice when the sensor goes silent.
 * New compared with step 2: a timer that sends the monitor a pulse every
 * second, so it wakes up and checks even when no messages arrive. */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <time.h>

#include "../common.h"

#define PULSE_TICK _PULSE_CODE_MINAVAIL  /* first pulse code free for us */
#define SILENT_SEC 3                     /* longer silence than this = fault */

typedef union {
    uint16_t      type;
    struct _pulse pulse;
    reading_msg_t reading;
} incoming_t;

static int    sensor_scoid;
static int    sensor_said_bye;
static int    sensor_silent;   /* 1 = we already reported the silence */
static time_t sensor_last;     /* when the sensor last spoke */

static time_t now_seconds(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);  /* never jumps backwards */
    return ts.tv_sec;
}

int main(void)
{
    name_attach_t *attach = name_attach(NULL, MONITOR_NAME, 0);
    if (attach == NULL) {
        perror("name_attach");
        return EXIT_FAILURE;
    }
    setvbuf(stdout, NULL, _IOLBF, 0);

    /* Connect to our own channel, and ask a timer to send a pulse down that
     * connection every second. _NTO_SIDE_CHANNEL keeps this connection out
     * of the range used for ordinary file descriptors. */
    int self = ConnectAttach(0, 0, attach->chid, _NTO_SIDE_CHANNEL, 0);
    struct sigevent event;
    SIGEV_PULSE_INIT(&event, self, SIGEV_PULSE_PRIO_INHERIT, PULSE_TICK, 0);
    timer_t timer;
    struct itimerspec every_second = { .it_value    = { .tv_sec = 1 },
                                       .it_interval = { .tv_sec = 1 } };
    if (self == -1 || timer_create(CLOCK_MONOTONIC, &event, &timer) == -1 ||
        timer_settime(timer, 0, &every_second, NULL) == -1) {
        perror("timer setup");
        return EXIT_FAILURE;
    }
    printf("monitor: ready as \"%s\"\n", MONITOR_NAME);

    uint32_t total = 0;

    for (;;) {
        incoming_t msg;
        struct _msg_info info;
        rcvid_t rcvid = MsgReceive(attach->chid, &msg, sizeof msg, &info);
        if (rcvid == -1) {
            perror("MsgReceive");
            break;
        }

        if (rcvid == 0) {
            if (msg.pulse.code == PULSE_TICK) {
                /* Once a second: has the sensor been quiet for too long? */
                if (sensor_scoid != 0 && !sensor_silent &&
                    now_seconds() - sensor_last > SILENT_SEC) {
                    sensor_silent = 1;
                    printf("monitor: *** SENSOR SILENT for more than %d s ***\n",
                           SILENT_SEC);
                }
            } else if (msg.pulse.code == _PULSE_CODE_DISCONNECT) {
                if (sensor_scoid != 0 && msg.pulse.scoid == sensor_scoid) {
                    if (sensor_said_bye) {
                        printf("monitor: sensor stopped normally\n");
                    } else {
                        printf("monitor: *** SENSOR CRASHED (no goodbye) ***\n");
                    }
                    sensor_scoid = 0;
                }
                ConnectDetach(msg.pulse.scoid);
            }
            continue;
        }

        switch (msg.type) {
        case _IO_CONNECT:
            MsgReply(rcvid, EOK, NULL, 0);
            break;

        case MSG_READING: {
            if (sensor_scoid != info.scoid) {
                sensor_scoid = info.scoid;
                sensor_said_bye = 0;
                sensor_silent = 0;
                printf("monitor: sensor connected\n");
            }
            if (sensor_silent) {
                sensor_silent = 0;
                printf("monitor: sensor is talking again\n");
            }
            sensor_last = now_seconds();
            total++;
            printf("monitor: reading #%u = %u\n",
                   (unsigned)msg.reading.number, (unsigned)msg.reading.value);
            reading_reply_t reply = { .total = total };
            MsgReply(rcvid, EOK, &reply, sizeof reply);
            break;
        }

        case MSG_BYE:
            MsgReply(rcvid, EOK, NULL, 0);
            if (info.scoid == sensor_scoid) {
                sensor_said_bye = 1;
            }
            break;

        default:
            MsgError(rcvid, ENOSYS);
            break;
        }
    }

    name_detach(attach, 0);
    return EXIT_FAILURE;
}
