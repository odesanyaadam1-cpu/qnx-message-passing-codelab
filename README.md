# Codelab: Your first QNX 8.0 message-passing app

**Build a sensor and a monitor that talk to each other, and notice when one of them crashes or freezes.**

| | |
|---|---|
| Time | About 45 minutes |
| Level | Beginner to QNX (you should know basic C) |
| Platform | QNX 8.0 (SDP 8.0), any x86_64 or aarch64le target, including a VM, QEMU or a Raspberry Pi 4 |
| Author | Adams Odesanya, Biomedical Engineering, University of Lagos |

In most operating systems, programs talk through files, sockets or shared memory. QNX gives you something more direct: **native message passing**, built into the microkernel. One program sends a message, the other receives it and replies, and the kernel handles the hand-over and the scheduling.

In this codelab you will build two small programs:

- a **monitor** that waits for readings, and
- a **sensor** that sends it readings.

You will grow them in three steps:

| Step | You learn | QNX calls |
|---|---|---|
| 1. Talk | Register a name, send a message, receive it, reply with data | `name_attach`, `name_open`, `MsgSend`, `MsgReceive`, `MsgReply` |
| 2. Notice a crash | Tell a planned stop apart from a crash | the **disconnect pulse**, `ConnectDetach` |
| 3. Notice silence | Wake up on a timer and spot a frozen sensor | `ConnectAttach`, `SIGEV_PULSE_INIT`, `timer_create` |

These are the same building blocks used in [VitalGuard](https://github.com/odesanyaadam1-cpu/vitalguard), a real-time patient monitor on QNX 8.0, where they let the monitor tell a faulty sensor apart from a sick patient.

---

## What you need

1. **QNX SDP 8.0**, free for non-commercial use through [QNX Everywhere](https://qnx.software/en/developers/get-started/qnx-everywhere). It gives you the `qcc` compiler.
2. **A QNX 8.0 target** you can reach over SSH. The easiest is a virtual machine made with `mkqnximage`, which comes with the SDP:

   ```
   mkdir %USERPROFILE%\qnxvm
   cd %USERPROFILE%\qnxvm
   mkqnximage --type=vmware --arch=x86_64 --build     (or --type=qemu on Linux)
   mkqnximage --run
   mkqnximage --getip
   ```

   The last command prints the VM's IP address. In this codelab it is written as `<target-ip>`. To log in with your own SSH key, add `--ssh-ident=<path to your .pub key>` to the `--build` command. The VitalGuard README shows a complete Windows example.
3. **This repository**, downloaded or cloned.

Every step below uses the same three commands: **build** on your computer, **copy** to the target, **run** on the target.

---

## Step 0: Build and copy

Open a terminal and set up the QNX tools. On Windows (Command Prompt):

```
%USERPROFILE%\qnx800\qnxsdp-env.bat
build.bat
```

On Linux or macOS:

```
source ~/qnx800/qnxsdp-env.sh
./build.sh
```

You should see `BUILD OK`. The programs for each step are now in `build/step1`, `build/step2` and `build/step3`. For a Raspberry Pi 4 or another 64-bit Arm target, set `ARCH=aarch64le` before building.

Copy them to the target:

```
ssh root@<target-ip> "mkdir -p /data/codelab"
scp -r build/step1 build/step2 build/step3 root@<target-ip>:/data/codelab/
```

Then log in to the target:

```
ssh root@<target-ip>
cd /data/codelab
```

---

## Step 1: Talk

### The idea: send, receive, reply

QNX message passing is **synchronous**. Three calls do all the work:

```
   sensor                                     monitor
     |                                           |
     |                                   MsgReceive()   <- waits (RECEIVE-blocked)
     |  MsgSend(reading) ------------------->    |
     |  waits (REPLY-blocked)                    |  handles the reading
     |  <------------------------ MsgReply(total)|
     |  carries on                               |
```

- The **monitor** calls `MsgReceive()` and sleeps until a message arrives.
- The **sensor** calls `MsgSend()`. The kernel copies the message straight into the monitor's buffer, and the sensor waits.
- The monitor calls `MsgReply()`. The kernel copies the reply back, and the sensor wakes up with the answer.

There is no queue to manage and no polling. The kernel also lends the monitor the sender's priority while it handles the message. That matters later, in real-time systems.

### How the sensor finds the monitor

The monitor publishes a **name** with `name_attach()`. That call creates a **channel** (where messages arrive) and registers it as `codelab_monitor`. The sensor calls `name_open("codelab_monitor")` and gets back a **connection ID** (`coid`) to that channel. The name is defined once, in [`common.h`](common.h), together with the message layouts both programs share:

```c
#define MONITOR_NAME "codelab_monitor"
#define MSG_READING (_IO_MAX + 1)

typedef struct {
    uint16_t type;    /* MSG_READING: always the first field */
    uint16_t value;
    uint32_t number;
} reading_msg_t;
```

Our message types start above `_IO_MAX`, because QNX uses the numbers below it for its own messages. You will meet one of those in a moment.

### The monitor

Open [`step1/monitor.c`](step1/monitor.c). The important part is the receive loop:

```c
rcvid_t rcvid = MsgReceive(attach->chid, &msg, sizeof msg, &info);

if (rcvid == 0) {            /* a pulse: no one to reply to */
    ...
    continue;
}

switch (msg.type) {
case _IO_CONNECT:            /* sent for us by name_open() */
    MsgReply(rcvid, EOK, NULL, 0);
    break;
case MSG_READING: {
    total++;
    reading_reply_t reply = { .total = total };
    MsgReply(rcvid, EOK, &reply, sizeof reply);   /* unblocks the sensor */
    break;
}
default:
    MsgError(rcvid, ENOSYS);  /* "I don't understand that" */
}
```

Three things to notice:

1. `MsgReceive()` returns a **receive ID** (`rcvid`). You pass it to `MsgReply()` so the kernel knows which waiting sender to wake up.
2. A `rcvid` of **0 means a pulse**, a small one-way notification with no sender waiting. Steps 2 and 3 use pulses.
3. When the sensor calls `name_open()`, the library sends the monitor an `_IO_CONNECT` message first. The monitor must reply to it, or `name_open()` would wait forever.

### The sensor

[`step1/sensor.c`](step1/sensor.c) is short:

```c
int coid = name_open(MONITOR_NAME, 0);
...
reading_msg_t msg = { .type = MSG_READING, .value = 70 + i, .number = i };
reading_reply_t reply;
MsgSend(coid, &msg, sizeof msg, &reply, sizeof reply);
printf("sensor: sent #%u, monitor has %u readings\n", i, reply.total);
...
name_close(coid);
```

One `MsgSend()` call both **sends** the reading and **receives** the reply.

### Run it

On the target:

```
./step1/monitor &
./step1/sensor
```

Expected output:

```
monitor: ready as "codelab_monitor"
monitor: reading #1 = 71
sensor: sent #1, monitor has 1 readings
monitor: reading #2 = 72
sensor: sent #2, monitor has 2 readings
...
monitor: reading #5 = 75
sensor: sent #5, monitor has 5 readings
```

The monitor's line always comes **before** the sensor's. The sensor cannot print until the monitor has replied, because that is how send-receive-reply works.

**Try this:** while the monitor is idle, run `pidin | grep monitor`. Its state is `RECEIVE`: blocked in `MsgReceive()`, using no CPU at all.

Stop the monitor before the next step, because only one program can own the name:

```
slay monitor
```

---

## Step 2: Notice a crash

A real monitor must know when a sensor **dies**. Waiting for readings that never come is not good enough. QNX can tell you immediately.

### The idea: the disconnect pulse

A channel made by `name_attach()` asks the kernel for **disconnect pulses**. Whenever a client's connection goes away, the kernel sends the monitor a pulse with code `_PULSE_CODE_DISCONNECT`. The pulse carries the **server connection ID** (`scoid`) of the client that left. It doesn't matter whether the client called `name_close()` or crashed.

That raises a question: how do you tell a planned stop from a crash? The answer is a **goodbye message**. A sensor that stops on purpose sends `MSG_BYE` first. If the disconnect pulse arrives without a goodbye, the sensor crashed.

### What changed

In [`step2/monitor.c`](step2/monitor.c), the monitor remembers which connection the sensor uses. `info.scoid` comes from `MsgReceive()`:

```c
case MSG_READING:
    if (sensor_scoid != info.scoid) {       /* a new sensor connection */
        sensor_scoid = info.scoid;
        sensor_said_bye = 0;
        printf("monitor: sensor connected\n");
    }
    ...
case MSG_BYE:                               /* a planned stop */
    MsgReply(rcvid, EOK, NULL, 0);
    if (info.scoid == sensor_scoid) sensor_said_bye = 1;
    break;
```

It then handles the disconnect pulse:

```c
if (msg.pulse.code == _PULSE_CODE_DISCONNECT) {
    if (sensor_scoid != 0 && msg.pulse.scoid == sensor_scoid) {
        if (sensor_said_bye) printf("monitor: sensor stopped normally\n");
        else                 printf("monitor: *** SENSOR CRASHED (no goodbye) ***\n");
        sensor_scoid = 0;
    }
    ConnectDetach(msg.pulse.scoid);   /* always free the connection */
}
```

`ConnectDetach(scoid)` matters. After a disconnect, the kernel keeps the server side of the connection until you release it.

The new [`step2/sensor.c`](step2/sensor.c) sends `MSG_BYE` before `name_close()`. When started with `crash`, it calls `abort()` after the third reading instead.

### Run it

```
./step2/monitor &
./step2/sensor
./step2/sensor crash
```

Expected output, normal run then crash:

```
monitor: sensor connected
monitor: reading #1 = 71
sensor: sent #1, monitor has 1 readings
...
monitor: reading #5 = 75
sensor: sent #5, monitor has 5 readings
monitor: sensor stopped normally

monitor: sensor connected
monitor: reading #1 = 71
sensor: sent #1, monitor has 6 readings
...
sensor: crashing now!
monitor: *** SENSOR CRASHED (no goodbye) ***
Abort (core dumped)
```

The reading numbers start again at #1, because each sensor run counts its own readings. The monitor's total keeps growing. `Abort (core dumped)` is the shell reporting that the sensor died. The monitor reports the crash **the moment** the process dies, with no timeout and no polling. QNX can do this because every connection is tracked by the microkernel.

```
slay monitor
```

---

## Step 3: Notice silence

A crash is easy to spot, because the connection disappears. A **frozen** sensor is harder: the process is still alive and connected, it just stops talking. The monitor sleeps in `MsgReceive()`, and with no messages arriving, it never wakes up to notice.

### The idea: a timer that sends pulses

You can ask a QNX timer to deliver a **pulse** to your own channel. The monitor then wakes up every second, even when no messages arrive, and checks how long ago the sensor last spoke.

Three calls set it up, in [`step3/monitor.c`](step3/monitor.c):

```c
#define PULSE_TICK _PULSE_CODE_MINAVAIL   /* first pulse code free for you */

/* 1. A connection to our own channel, for the timer to send pulses on. */
int self = ConnectAttach(0, 0, attach->chid, _NTO_SIDE_CHANNEL, 0);

/* 2. Describe the event: "send a pulse with code PULSE_TICK on `self`". */
struct sigevent event;
SIGEV_PULSE_INIT(&event, self, SIGEV_PULSE_PRIO_INHERIT, PULSE_TICK, 0);

/* 3. Create a timer that fires that event every second. */
timer_t timer;
struct itimerspec every_second = { .it_value = { .tv_sec = 1 },
                                   .it_interval = { .tv_sec = 1 } };
timer_create(CLOCK_MONOTONIC, &event, &timer);
timer_settime(timer, 0, &every_second, NULL);
```

`_NTO_SIDE_CHANNEL` keeps this internal connection out of the numbers used for ordinary file descriptors. `CLOCK_MONOTONIC` never jumps when someone changes the system time, which makes it the right clock for measuring silence.

The pulse arrives in the same `MsgReceive()` loop as everything else:

```c
if (msg.pulse.code == PULSE_TICK) {
    if (sensor_scoid != 0 && !sensor_silent &&
        now_seconds() - sensor_last > SILENT_SEC) {
        sensor_silent = 1;
        printf("monitor: *** SENSOR SILENT for more than %d s ***\n", SILENT_SEC);
    }
}
```

Each reading updates `sensor_last`. If a silent sensor speaks again, the monitor reports `sensor is talking again`.

The new [`step3/sensor.c`](step3/sensor.c) has a `freeze` mode: after the third reading it sleeps for 6 seconds, still connected, then carries on.

### Run it

```
./step3/monitor &
./step3/sensor freeze
```

Expected output:

```
monitor: sensor connected
monitor: reading #1 = 71
sensor: sent #1, monitor has 1 readings
monitor: reading #2 = 72
sensor: sent #2, monitor has 2 readings
monitor: reading #3 = 73
sensor: sent #3, monitor has 3 readings
sensor: freezing for 6 seconds...
monitor: *** SENSOR SILENT for more than 3 s ***
monitor: sensor is talking again
monitor: reading #4 = 74
sensor: sent #4, monitor has 4 readings
...
monitor: sensor stopped normally
```

The crash detection from step 2 still works too. Try `./step3/sensor crash`.

```
slay monitor
```

---

## What you built

Your monitor now handles three kinds of trouble, using only microkernel features:

| Situation | How the monitor knows | Delay |
|---|---|---|
| Sensor sends a reading | `MsgReceive()` returns it | immediate |
| Sensor crashes | disconnect pulse from the kernel | immediate |
| Sensor freezes | timer pulse, then a check of the last reading's time | about 3 to 4 seconds |

This is the core of a fault-tolerant system on QNX: small, separate processes, so one failing part cannot take down the others, and a supervisor that the kernel tells about every failure.

## Troubleshooting

| Problem | Fix |
|---|---|
| `qcc not found` | Run `qnxsdp-env.bat` (Windows) or `source qnxsdp-env.sh` (Linux/macOS) in the same terminal first. |
| `name_attach: File exists` | An old monitor is still running. Run `slay monitor`. |
| `name_open (is the monitor running?): No such file or directory` | Start the monitor first, with `&` so it runs in the background. |
| `Permission denied` when running a program | Run `chmod +x step*/monitor step*/sensor` on the target. |
| Nothing prints from the monitor | Make sure you are running the program for the same step, for example `step2/monitor` with `step2/sensor`. |
| The monitor's total keeps counting from an earlier run, or step 3 never prints `SENSOR SILENT` | The previous step's monitor is still running and answering. Run `slay monitor`, check `pidin \| grep monitor` shows nothing, then start the new step's monitor. |

## Going further

- **Priorities.** Give the monitor a higher priority than ordinary programs with `pthread_setschedparam()` and `SCHED_RR`. While it handles a message, QNX runs it at the sender's priority (priority inheritance). VitalGuard measured that this cut its worst-case decision delay from 107 ms to under 9 ms under heavy load.
- **A watchdog.** Use `posix_spawn()` and `waitpid()` to start the sensor and restart it when it crashes.
- **More sensors.** Keep one record per `scoid` and handle several sensors in the same loop.

All three are done in [VitalGuard](https://github.com/odesanyaadam1-cpu/vitalguard).

## Licence

MIT. See [LICENSE](LICENSE).
