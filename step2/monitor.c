/* Step 2 monitor: also notice when the sensor crashes.
 * New compared with step 1: MSG_BYE, and the disconnect pulse is used to
 * tell a planned stop apart from a crash. */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>

#include "../common.h"

typedef union {
    uint16_t      type;
    struct _pulse pulse;
    reading_msg_t reading;
} incoming_t;

/* What the monitor remembers about the sensor. */
static int sensor_scoid;   /* the sensor's connection, 0 = none yet */
static int sensor_said_bye;

int main(void)
{
    name_attach_t *attach = name_attach(NULL, MONITOR_NAME, 0);
    if (attach == NULL) {
        perror("name_attach");
        return EXIT_FAILURE;
    }
    setvbuf(stdout, NULL, _IOLBF, 0);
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
            if (msg.pulse.code == _PULSE_CODE_DISCONNECT) {
                /* The kernel sends this when a client's connection goes
                 * away: after name_close(), or because the process died. */
                if (sensor_scoid != 0 && msg.pulse.scoid == sensor_scoid) {
                    if (sensor_said_bye) {
                        printf("monitor: sensor stopped normally\n");
                    } else {
                        printf("monitor: *** SENSOR CRASHED (no goodbye) ***\n");
                    }
                    sensor_scoid = 0;
                }
                ConnectDetach(msg.pulse.scoid);  /* free the connection */
            }
            continue;
        }

        switch (msg.type) {
        case _IO_CONNECT:
            MsgReply(rcvid, EOK, NULL, 0);
            break;

        case MSG_READING: {
            if (sensor_scoid != info.scoid) {  /* a new sensor connection */
                sensor_scoid = info.scoid;
                sensor_said_bye = 0;
                printf("monitor: sensor connected\n");
            }
            total++;
            printf("monitor: reading #%u = %u\n",
                   (unsigned)msg.reading.number, (unsigned)msg.reading.value);
            reading_reply_t reply = { .total = total };
            MsgReply(rcvid, EOK, &reply, sizeof reply);
            break;
        }

        case MSG_BYE:  /* a planned stop is not a fault */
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
