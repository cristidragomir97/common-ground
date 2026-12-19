/** @file
 * C ABI for passive Linux desktop applications.
 */
#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/** Opaque single-threaded Linux SocketCAN node. */
typedef struct cg_node cg_node;
/**
 * Receive one decoded and filtered observation during cg_spin().
 * @param user Context passed to cg_subscribe().
 * @param source Cyphal source node ID.
 * @param subject Configured subject ID.
 * @param timestamp Local monotonic microseconds at first frame processing.
 * @param payload Borrowed serialized DSDL bytes, valid only during the call.
 * @param size Number of bytes in payload.
 * @warning Do not close or recursively spin the node inside this callback.
 */
typedef void (*cg_listener)(void* user, uint8_t source, uint16_t subject, uint64_t timestamp,
                            const uint8_t* payload, size_t size);

/**
 * Open a nonblocking SocketCAN FD interface for a passive desktop node.
 * @param name Linux interface name, e.g. vcan0.
 * @param id Unique node ID in [0,127].
 * @return Owned handle, or NULL with errno set. Release with cg_close().
 */
cg_node* cg_open(const char* name, uint8_t id);
/** Destroy a handle and discard queued frames. NULL is accepted. */
void cg_close(cg_node* node);
/**
 * Install one listener per observation subject before cg_begin().
 * @param node Handle from cg_open().
 * @param subject Example deployment subject ID. Commands are excluded.
 * @param source Filter by node ID, or 255 for any named source.
 * @param device Deliver only this device, or zero for the whole batch.
 * @param listener Function retained until cg_close().
 * @param user Opaque application pointer retained alongside listener.
 * @return 0 on success or a negative errno value.
 */
int cg_subscribe(cg_node* node, uint16_t subject, uint8_t source, uint8_t device,
                 cg_listener listener, void* user);
/** Start the passive lifecycle once. Returns 0 or a negative errno value. */
int cg_begin(cg_node* node);
/**
 * Validate and enqueue one canonical DSDL payload on an example subject.
 * @param node Started desktop handle.
 * @param subject Subject ID from cg/example_ports.h.
 * @param payload Borrowed bytes copied before this function returns.
 * @param size Exact serialized length without CAN padding.
 * @param ttl_us Positive transmit lifetime in microseconds from now.
 * @return 0 when queued, -EAGAIN on backpressure, or another negative errno.
 */
int cg_publish(cg_node* node, uint16_t subject, const uint8_t* payload, size_t size, uint64_t ttl_us);
/**
 * Service lifecycle and up to eight RX and eight TX frames without waiting.
 * @return 0 on success or a negative errno. Repeat regularly even when idle.
 */
int cg_spin(cg_node* node);
#ifdef __cplusplus
}
#endif
