/* Step 2 sensor. Usage: sensor [crash]
 * Normally sends five readings and says goodbye. With "crash" it dies
 * after the third reading, without saying goodbye. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <unistd.h>

#include "../common.h"

int main(int argc, char *argv[])
{
    int crash = argc > 1 && strcmp(argv[1], "crash") == 0;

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
        if (MsgSend(coid, &msg, sizeof msg, &reply, sizeof reply) == -1) {
            perror("MsgSend");
            name_close(coid);
            return EXIT_FAILURE;
        }
        printf("sensor: sent #%u, monitor has %u readings\n",
               (unsigned)i, (unsigned)reply.total);

        if (crash && i == 3) {
            printf("sensor: crashing now!\n");
            abort();  /* the process dies; the kernel cleans up after it */
        }
        sleep(1);
    }

    /* Tell the monitor this stop is planned, then disconnect. */
    uint16_t bye = MSG_BYE;
    MsgSend(coid, &bye, sizeof bye, NULL, 0);
    name_close(coid);
    return EXIT_SUCCESS;
}
