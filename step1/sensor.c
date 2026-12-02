/* Step 1 sensor: find the monitor by name and send it five readings. */
#include <stdio.h>
#include <stdlib.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <unistd.h>

#include "../common.h"

int main(void)
{
    /* 1. Look up the monitor's name and get a connection (coid) to it. */
    int coid = name_open(MONITOR_NAME, 0);
    if (coid == -1) {
        perror("name_open (is the monitor running?)");
        return EXIT_FAILURE;
    }

    for (uint32_t i = 1; i <= 5; i++) {
        reading_msg_t msg = { .type = MSG_READING,
                              .value = (uint16_t)(70 + i),
                              .number = i };
        reading_reply_t reply;

        /* 2. Send, then stay blocked until the monitor replies. */
        if (MsgSend(coid, &msg, sizeof msg, &reply, sizeof reply) == -1) {
            perror("MsgSend");
            name_close(coid);
            return EXIT_FAILURE;
        }
        printf("sensor: sent #%u, monitor has %u readings\n",
               (unsigned)i, (unsigned)reply.total);
        sleep(1);
    }

    /* 3. Close the connection. */
    name_close(coid);
    return EXIT_SUCCESS;
}
