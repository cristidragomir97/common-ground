/** @file
 * C ABI for Linux desktop applications.
 */
#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/** Opaque single-threaded Linux SocketCAN node. */
typedef struct bento_node bento_node;
/**
 * Receive one decoded and filtered observation during bento_spin().
 * @param user Context passed to bento_subscribe().
 * @param source Cyphal source node ID.
 * @param subject Configured subject ID.
 * @param timestamp Local monotonic microseconds at first frame processing.
 * @param payload Borrowed serialized DSDL bytes, valid only during the call.
 * @param size Number of bytes in payload.
 * @warning Do not close or recursively spin the node inside this callback.
 */
typedef void (*bento_listener)(void* user, uint8_t source, uint16_t subject, uint64_t timestamp,
                            const uint8_t* payload, size_t size);

/**
 * Open a nonblocking SocketCAN FD interface for a passive desktop node.
 * @param name Linux interface name, e.g. vcan0.
 * @param id Unique node ID in [0,127].
 * @return Owned handle, or NULL with errno set. Release with bento_close().
 */
bento_node* bento_open(const char* name, uint8_t id);
/** Destroy a handle and discard queued frames. NULL is accepted. */
void bento_close(bento_node* node);
/**
 * Install one listener per observation subject before bento_begin().
 * @param node Handle from bento_open().
 * @param subject Example deployment subject ID. Commands are excluded.
 * @param source Filter by node ID, or 255 for any named source.
 * @param device Deliver only this device, or zero for the whole batch.
 * @param listener Function retained until bento_close().
 * @param user Opaque application pointer retained alongside listener.
 * @return 0 on success or a negative errno value.
 */
int bento_subscribe(bento_node* node, uint16_t subject, uint8_t source, uint8_t device,
                 bento_listener listener, void* user);
/** Start the lifecycle once. Returns 0 or a negative errno value. */
int bento_begin(bento_node* node);
/**
 * Validate and enqueue one canonical DSDL payload on an example subject.
 * @param node Started desktop handle.
 * @param subject Subject ID from bento/example_ports.h.
 * @param payload Borrowed bytes copied before this function returns.
 * @param size Exact serialized length without CAN padding.
 * @param ttl_us Positive transmit lifetime in microseconds from now.
 * @return 0 when queued, -EAGAIN on backpressure, or another negative errno.
 */
int bento_publish(bento_node* node, uint16_t subject, const uint8_t* payload, size_t size, uint64_t ttl_us);
/**
 * Service lifecycle and up to eight RX and eight TX frames without waiting.
 * @return 0 on success or a negative errno. Repeat regularly even when idle.
 */
int bento_spin(bento_node* node);
/** Commit one validated motor batch synchronously. Null data invalidates all targets.
 * Return 1 to accept the entire batch, 0 to reject. Never reenter the handle. */
typedef int (*bento_commit)(const uint8_t* data, size_t size);
/** Borrow an RPC transfer during spin. Reply after spin using the same transfer ID. */
typedef void (*bento_rpc)(int request, uint16_t port, uint8_t peer, uint8_t tid,
                          const uint8_t* data, size_t size);
/** Open a desktop service endpoint. A nonzero motor count enables controlled operation.
 * Keep callbacks alive until close. Watchdog (also first-command grace) and activation timeout are in microseconds. */
bento_node* bento_endpoint(const char* interface_name, uint8_t id, uint8_t motors,
                           uint64_t watchdog, uint64_t startup, bento_commit commit, bento_rpc rpc);
/** Register a motor (1) or IMU (2) before begin. Returns zero or negative errno. */
int bento_device(bento_node*, uint8_t id, uint8_t profile, const char* name, uint32_t capabilities);
/** Serialize current node.Status into caller storage. Returns length or negative errno. */
int bento_status(bento_node*, uint8_t* data, size_t capacity);
/** Dispatch a received Authority or Action operation. Returns a Bento result code. */
int bento_control(bento_node*, uint16_t service, uint8_t operation, uint8_t source,
                  uint64_t boot_nonce, uint64_t generation);
/** Enter (1) or leave (0) local maintenance. Returns a Bento result code. */
int bento_maintenance(bento_node*, int enter);
/** Queue an RPC request (1) or response (0) with a 100 ms lifetime. */
int bento_service_send(bento_node*, int request, uint16_t port, uint8_t peer, uint8_t tid,
                       const uint8_t* data, size_t size);
/** Queue a serialized standard Heartbeat on subject 7509. */
int bento_heartbeat(bento_node*, const uint8_t* data, size_t size);
#ifdef __cplusplus
}
#endif
