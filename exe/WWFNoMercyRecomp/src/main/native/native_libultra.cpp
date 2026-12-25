// native_libultra.cpp -- Direct native implementations of ultramodern OS calls.
// Thin wrappers around the ultramodern libultra message-queue and thread calls.
#include <cstdint>
#include <ultramodern/ultra64.h>

extern uint8_t* lift_rdram;

namespace native {

// Receives a message from queue `mq` into `msg` (blocking or not per `flag`);
// returns the osRecvMesg status.
int32_t os_recv_mesg_impl(int32_t mq, int32_t msg, int32_t flag) {
    return ::osRecvMesg(lift_rdram, mq, msg, flag);
}

// Receives a message from queue `mq` directly into a native host s32* (no guest stack slot).
int32_t os_recv_mesg_host_impl(int32_t mq, int32_t* out_msg, int32_t flag) {
    return ::osRecvMesgHost(lift_rdram, mq, out_msg, flag);
}

// Posts `msg` to queue `mq` (blocking or not per `flag`);
// returns the osSendMesg status.
int32_t os_send_mesg_impl(int32_t mq, int32_t msg, int32_t flag) {
    return ::osSendMesg(lift_rdram, mq, msg, flag);
}

// Starts guest thread `t`.
void os_start_thread_impl(int32_t t) {
    ::osStartThread(lift_rdram, t);
}

// Changes the priority of guest thread `t` to `pri`.
void os_set_thread_pri_impl(int32_t t, int32_t pri) {
    ::osSetThreadPri(lift_rdram, t, pri);
}

} // namespace native
