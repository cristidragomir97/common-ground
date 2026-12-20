#include <bento/node.hpp>
#include <uavcan/node/GetInfo_1_0.h>
#include <uavcan/node/Heartbeat_1_0.h>
#include <Arduino.h>
#include "can_link.hpp"
#ifdef MOD_IMU
#include "mod_imu.hpp"
#else
#include "motor_bank.hpp"
#endif

namespace {
using namespace bento;
static_assert(NODE_ID > 0 && NODE_ID <= 127);
#ifdef MOD_IMU
constexpr bool controlled = false;
constexpr RuntimeConfig config{NODE_ID, 255, false, true, 0, 0, nullptr, 0};
#else
constexpr bool controlled = true;
constexpr RuntimeConfig config{NODE_ID, 255, true, false, 15000000, 250000, module::timers, module::count};
#endif
Outcome result(bool success) {
    return success ? Outcome{Completion::Succeeded, Runtime::Ok, 0}
                   : Outcome{Completion::Failed, Runtime::HardwareFailure, 0};
}
Outcome ok(void *) {
    return result(true);
}
Outcome init(void *) {
    return result(module::init());
}
Outcome stop(void *, Reason) {
    return result(module::stop());
}
void fault(void *, uint16_t, DeviceId, uint32_t) {
    module::invalidate();
}
LifecycleHooks hooks{nullptr,
                     init,
                     ok,
                     ok,
                     stop,
                     stop,
                     init,
                     fault,
                     ok,
                     ok,
                     ok,
                     nullptr,
                     [](void *) { module::invalidate(); }};
alignas(O1HEAP_ALIGNMENT) uint8_t arena[6144];
Node<module::count, controlled ? 1 : 0, 2> device({nullptr, link_fd::now, link_fd::nonce, link_fd::receive,
                                                   link_fd::send},
                                                  hooks, config, arena, sizeof arena, 24);
constexpr uint16_t identity = BENTO_EXAMPLE_SERVICE_NODE_GET_IDENTITY;
constexpr uint16_t descriptor = BENTO_EXAMPLE_SERVICE_NODE_GET_DEVICE;
constexpr uint16_t authority = BENTO_EXAMPLE_SERVICE_NODE_AUTHORITY;
constexpr uint16_t action = BENTO_EXAMPLE_SERVICE_NODE_ACTION;
constexpr uint16_t info = uavcan_node_GetInfo_1_0_FIXED_PORT_ID_;
constexpr uint16_t ports[]{identity, descriptor, authority, action, info};
CanardRxSubscription requests[5]{};
bool online = false;
uint32_t can_error = 0;
uint32_t missed = 0;

template <class T, size_t N> void text(T &field, const char (&s)[N]) {
    static_assert(N - 1 <= sizeof field.elements);
    memcpy(field.elements, s, N - 1);
    field.count = N - 1;
}
template <class T, auto encode, size_t Capacity> bool reply(CanardTransferMetadata meta, const T &response) {
    uint8_t bytes[Capacity];
    size_t size = sizeof bytes;
    meta.transfer_kind = CanardTransferKindResponse;
    return !encode(&response, bytes, &size) &&
           device.bus.push(meta, link_fd::now(nullptr) + 100000, bytes, size);
}

template <class Request, class Response, auto decode, auto encode>
bool control(const CanardRxTransfer &transfer) {
    Request request{};
    Response response{};
    auto meta = transfer.metadata;
    auto len = transfer.payload_size;
    // Refuse DSDL implicit zero-extension of authority fields.
    if (len < 17 || decode(&request, static_cast<const uint8_t *>(transfer.payload), &len))
        return false;
    auto &r = device.runtime;
    const auto src = meta.remote_node_id;
    const auto boot = request.boot_nonce;
    const auto grant = request.generation;
    uint8_t code = Runtime::Invalid;
    if (meta.port_id == authority) {
        if (request.operation == 1)
            code = r.acquire(src, boot, grant).result_code;
        if (request.operation == 2)
            code = r.revoke(src, boot, grant).result_code;
    } else {
        if (request.operation == 1) {
#ifndef MOD_IMU
            if (!module::armed)
                code = Runtime::Unavailable;
            else
#endif
                code = r.activate(src, boot, grant).result_code;
        }
        if (request.operation == 2)
            code = r.deactivate(src, boot, grant).result_code;
        if (request.operation == 3 && !grant)
            code = r.recover(src, boot).result_code;
    }
    response.result.code = code;
    response.status = r.status();
    return reply<Response, encode, 64>(meta, response);
}

bool service(void *, const CanardRxTransfer &transfer) {
    const auto meta = transfer.metadata;
    if (meta.transfer_kind != CanardTransferKindRequest)
        return false;
    const auto uid = R_BSP_UniqueIdGet()->unique_id_words;
    switch (meta.port_id) {
    case identity: {
        bento_node_GetIdentity_Response_0_1 response{};
        memcpy(response.logical_uuid, uid, 16);
        text(response.friendly_name, module::name);
        response.device_count = device.devices().size();
        response.requires_controller = controlled;
        response.backup_node_id = Runtime::nobody;
        return reply<decltype(response), bento_node_GetIdentity_Response_0_1_serialize_, 96>(meta, response);
    }
    case descriptor: {
        bento_node_GetDevice_Request_0_1 req{};
        bento_node_GetDevice_Response_0_1 response{};
        auto len = transfer.payload_size;
        if (!len || bento_node_GetDevice_Request_0_1_deserialize_(
                        &req, static_cast<const uint8_t *>(transfer.payload), &len))
            return false;
        if (auto *d = device.devices().at(req.index))
            response.device = *d;
        else
            response.result.code = Runtime::Invalid;
        return reply<decltype(response), bento_node_GetDevice_Response_0_1_serialize_, 64>(meta, response);
    }
    case info: {
        uavcan_node_GetInfo_Response_1_0 response{};
        memcpy(response.unique_id, uid, 16);
        text(response.name, module::implementation);
        response.protocol_version.major = 1;
        response.software_version.minor = 4;
        return reply<decltype(response), uavcan_node_GetInfo_Response_1_0_serialize_,
                     uavcan_node_GetInfo_Response_1_0_SERIALIZATION_BUFFER_SIZE_BYTES_>(meta, response);
    }
    case authority:
        return control<bento_node_Authority_Request_0_1, bento_node_Authority_Response_0_1,
                       bento_node_Authority_Request_0_1_deserialize_,
                       bento_node_Authority_Response_0_1_serialize_>(transfer);
    case action:
        return control<bento_node_Action_Request_0_1, bento_node_Action_Response_0_1,
                       bento_node_Action_Request_0_1_deserialize_, bento_node_Action_Response_0_1_serialize_>(
            transfer);
    }
    return false;
}

bool start() {
    for (unsigned i = 0; i < module::count; ++i) {
        char label[16];
#ifdef MOD_IMU
        strcpy(label, "LSM6DSOX");
#else
        snprintf(label, sizeof label, "Motor %u", i + 1);
        module::timers[i] = {DeviceId(i + 1), 250000};
#endif
        if (!device.device(i + 1, module::profile, label, module::capabilities))
            return false;
    }
#ifndef MOD_IMU
    if (!device.commands<msg::MotorCommand>(module::commit))
        return false;
#endif
    device.services(service, nullptr);
    for (unsigned i = 0; i < 5; ++i)
        if (!device.bus.subscribe(requests[i], CanardTransferKindRequest, ports[i], 32))
            return false;
    device.begin();
    // Faulted hardware still needs discovery, status and local recovery.
    return device.runtime.status().boot_nonce != 0;
}

void heartbeat(Microseconds now) {
    static uint8_t tid = 0;
    uavcan_node_Heartbeat_1_0 beat{};
    beat.uptime = now / 1000000;
    const auto state = device.runtime.status().state;
    beat.mode.value = state == Runtime::Maintenance ? 2 : 0;
    beat.health.value = state == Runtime::Fault ? 2 : 0;
    uint8_t data[7];
    size_t length = sizeof data;
    if (!uavcan_node_Heartbeat_1_0_serialize_(&beat, data, &length) &&
        device.bus.push({CanardPriorityNominal, CanardTransferKindMessage,
                         uavcan_node_Heartbeat_1_0_FIXED_PORT_ID_, CANARD_NODE_ID_UNSET, tid},
                        now + 100000, data, length))
        tid = (tid + 1) & 31;
    else
        ++missed;
}

// Do not block watchdog processing when a connected USB host stops reading.
void report() {
    if (!Serial || Serial.availableForWrite() < 48)
        return;
    const auto &s = device.runtime.status();
    Serial.print(module::name);
    Serial.print(" id=");
    Serial.print(NODE_ID);
    Serial.print(" online=");
    Serial.println(online);
    if (!online) {
        Serial.print("CAN error: ");
        Serial.println(can_error, HEX);
        return;
    }
    if (Serial.availableForWrite() < 60)
        return;
    Serial.print("state=");
    Serial.print(s.state);
    Serial.print(" owner=");
    Serial.print(s.owner_node_id);
    Serial.print(" fault=");
    Serial.print(s.fault.code);
    Serial.print(" device=");
    Serial.print(s.fault.device_id);
#ifndef MOD_IMU
    Serial.print(" armed=");
    Serial.print(module::armed);
#endif
    Serial.println();
    if (Serial.availableForWrite() >= 24) {
        Serial.print("missed=");
        Serial.println(missed);
    }
}
void console() {
    static char line[32];
    static unsigned used = 0;
    for (unsigned i = 0; i < 32 && Serial.available(); ++i) {
        char c = Serial.read();
        if (c == '\r')
            continue;
        if (c != '\n') {
            if (used < sizeof line)
                line[used++] = c;
            continue;
        }
        if (used == sizeof line) {
            used = 0;
            continue;
        }
        line[used] = 0;
        used = 0;
        auto &r = device.runtime;
        if (!strcmp(line, "status")) {
            report();
            return;
        }
        if (!online) {
            report();
            return;
        }
        if (!strcmp(line, "maintenance"))
            r.enter_maintenance();
        else if (!strcmp(line, "exit"))
            r.exit_maintenance();
        else if (!strcmp(line, "recover"))
            r.local_recover();
#ifndef MOD_IMU
        else if (!strcmp(line, "arm") && r.status().state == Runtime::Ready)
            module::armed = true;
        else if (!strcmp(line, "disarm")) {
            module::invalidate();
            if (r.status().state == Runtime::Active)
                r.enter_maintenance();
        }
#endif
        else {
            if (Serial.availableForWrite() >= 55)
                Serial.println("status maintenance exit recover | motors: arm disarm");
            return;
        }
        report();
    }
}
} // namespace

void setup() {
    Serial.begin(115200);
    module::open();
    can_error = link_fd::begin();
    online = !can_error && start();
}

void loop() {
    console();
    if (!online)
        return;
    link_fd::chip.poll();
    device.spin(16);
    const auto now = link_fd::now(nullptr);
    auto &r = device.runtime;
    const auto &status = r.status();
    static Microseconds next_status = 0, next_beat = 0, next_sample = 0;
    static msg::Status last{};
    if (now >= next_status || status.state != last.state || status.generation != last.generation ||
        status.fault.code != last.fault.code) {
        if (!device.publisher<msg::Status>().publish(status, now + 100000))
            ++missed;
        last = status;
        next_status = now + 200000;
    }
    if (now >= next_beat) {
        heartbeat(now);
        next_beat = now + 950000;
    }
    if (now < next_sample || (status.state != Runtime::Ready && status.state != Runtime::Active))
        return;
#ifdef MOD_IMU
    next_sample = now + module::period;
    if (!module::sample()) {
        r.fault(256, 1, 0);
        return;
    }
#else
    static unsigned index = 0;
    next_sample = now + module::slot;
    auto &sample = module::state.motors.elements[index];
    const auto &target = module::targets[index];
    if (!module::exchange(index + 1, target, sample)) {
        r.fault(260, index + 1, 0);
        return;
    }
    sample.mode = target.mode;
    index = (index + 1) % module::count;
    if (index)
        return; // Publish only after a complete round-robin scan.
#endif
    if (!device.publisher<module::State>().publish(module::state, now + 50000))
        ++missed;
}
