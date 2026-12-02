/* Step 3 sensor. Usage: sensor [crash|freeze]
 * "crash"  dies after the third reading without saying goodbye.
 * "freeze" stays connected but goes quiet for 6 seconds after the third
 *          reading, then carries on. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <unistd.h>

#include "../common.h"

int main(int argc, char *argv[])
{
    const char *mode = argc > 1 ? argv[1] : "normal";
    int crash  = strcmp(mode, "crash") == 0;
    int freeze = strcmp(mode, "freeze") == 0;

    int coid = name_open(MONITOR_NAME, 0);
    if (coid == -1) {
        perror("name_open (is the monitor running?)");
        return EXIT_FAILURE;
    }

    for (uint32_t i = 1; i <= 6; i++) {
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
            abort();
        }
        if (freeze && i == 3) {
            printf("sensor: freezing for 6 seconds...\n");
            sleep(6);  /* still alive and connected, just silent */
        }
        sleep(1);
    }

    uint16_t bye = MSG_BYE;
    MsgSend(coid, &bye, sizeof bye, NULL, 0);
    name_close(coid);
    return EXIT_SUCCESS;
}
