#include "nano_lifecycle.h"
#ifndef NANO_HOST_TEST
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <wups.h>
#endif

// WUT declares void, WiiUBrew documents int. Preserve the possible integer
// result across logging. Never fabricate success or skip the original call.
// Read only OS clock and thread identity. No socket/AC calls in the recorder.
namespace {
inline uint32_t lifeNow(){ return uint32_t(OSTicksToMilliseconds(OSGetSystemTime())); }
inline int observeSocketLifecycle(bool init,int (*original)()) {
    if(!NanoLife::armed.load()) return original();
    auto ticket=NanoLife::enter(init,OSGetCurrentThread(),lifeNow());
    const int result=original();
    if(ticket.id<NanoLife::limit) NanoLife::leave(ticket,lifeNow(),result);
    return result;
}
}
DECL_FUNCTION(int, socket_lib_init, void) {
    return observeSocketLifecycle(true,real_socket_lib_init);
}
DECL_FUNCTION(int, socket_lib_finish, void) {
    return observeSocketLifecycle(false,real_socket_lib_finish);
}
WUPS_MUST_REPLACE_FOR_PROCESS(socket_lib_init,WUPS_LOADER_LIBRARY_NSYSNET,socket_lib_init,WUPS_FP_TARGET_PROCESS_GAME);
WUPS_MUST_REPLACE_FOR_PROCESS(socket_lib_finish,WUPS_LOADER_LIBRARY_NSYSNET,socket_lib_finish,WUPS_FP_TARGET_PROCESS_GAME);
