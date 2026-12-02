/* Step 1 monitor: register a name and answer every reading it receives. */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>

#include "../common.h"

/* Anything that can arrive on our channel: one of our messages, a pulse,
 * or a QNX system message. A union makes the buffer big enough for all. */
typedef union {
    uint16_t      type;
    struct _pulse pulse;
    reading_msg_t reading;
} incoming_t;

int main(void)
{
    /* 1. Create a channel and publish it under a name. */
    name_attach_t *attach = name_attach(NULL, MONITOR_NAME, 0);
    if (attach == NULL) {
        perror("name_attach");
        return EXIT_FAILURE;
    }
    setvbuf(stdout, NULL, _IOLBF, 0);  /* print each line straight away */
    printf("monitor: ready as \"%s\"\n", MONITOR_NAME);

    uint32_t total = 0;

    for (;;) {
        incoming_t msg;
        struct _msg_info info;

        /* 2. Block here until something arrives. */
        rcvid_t rcvid = MsgReceive(attach->chid, &msg, sizeof msg, &info);
        if (rcvid == -1) {
            perror("MsgReceive");
            break;
        }

        if (rcvid == 0) {
            /* A pulse: a tiny one-way notification, nobody to reply to.
             * For now we only tidy up when a client disconnects. */
            if (msg.pulse.code == _PULSE_CODE_DISCONNECT) {
                ConnectDetach(msg.pulse.scoid);
            }
            continue;
        }

        /* 3. A real message: the sender is blocked until we reply. */
        switch (msg.type) {
        case _IO_CONNECT:  /* sent for us by name_open() */
            MsgReply(rcvid, EOK, NULL, 0);
            break;

        case MSG_READING: {
            total++;
            printf("monitor: reading #%u = %u\n",
                   (unsigned)msg.reading.number, (unsigned)msg.reading.value);
            reading_reply_t reply = { .total = total };
            MsgReply(rcvid, EOK, &reply, sizeof reply);  /* unblocks sensor */
            break;
        }

        default:  /* something we do not understand */
            MsgError(rcvid, ENOSYS);
            break;
        }
    }

    name_detach(attach, 0);
    return EXIT_FAILURE;
}
