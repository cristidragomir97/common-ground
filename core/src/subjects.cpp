#include <bento/subjects.hpp>

namespace bento::detail {
bool field(bool valid, float v) { return valid ? std::isfinite(v) : v == 0; }
bool sample(const bento_motor_Target_0_1& t) {
    return t.mode <= 6 && std::isfinite(t.value) &&
           ((t.mode != 0 && t.mode != 6) || t.value == 0) &&
           (t.mode != 5 || std::abs(t.value) <= 1);
}
bool io_value(unsigned kind, float value) {
    return (kind == 1 && (value == 0 || value == 1)) ||
           (kind == 2 && std::isfinite(value)) || (kind == 3 && value >= 0 && value <= 1);
}
bool sample(const bento_io_Target_0_1& t) { return io_value(t.kind,t.value); }
bool sample(const bento_io_Sample_0_1& t) {
    return io_value(t.kind,t.value) && (t.valid || t.value == 0);
}
bool sample(const bento_motor_Sample_0_1& s) {
    return s.mode <= 6 && s.valid <= 63 && field(s.valid & 1,s.position_rad) &&
        field(s.valid & 2,s.velocity_rad_s) && field(s.valid & 4,s.current_a) &&
        field(s.valid & 8,s._torque_nm) && field(s.valid & 16,s.voltage_v) &&
        field(s.valid & 32,s.temperature_k);
}
bool sample(const bento_power_Sample_0_1& s) {
    return s.valid <= 7 && field(s.valid & 1,s.voltage_v) && field(s.valid & 2,s.current_a)
        && ((s.valid & 4) || !s.enabled);
}
bool sample(const bento_battery_Sample_0_1& s) {
    if (s.cell_voltage_v.count > 32 || (!(s.valid & 16) && s.cell_voltage_v.count)) return false;
    for (std::size_t i=0; i<s.cell_voltage_v.count; ++i)
        if (!std::isfinite(s.cell_voltage_v.elements[i])) return false;
    return s.valid <= 127 && field(s.valid & 1,s.voltage_v) && field(s.valid & 2,s.current_a) &&
        field(s.valid & 4,s.state_of_charge) && s.state_of_charge >= 0 && s.state_of_charge <= 1 &&
        field(s.valid & 8,s.temperature_k) && ((s.valid & 32) || !s.discharge_allowed) &&
        ((s.valid & 64) || !s.charge_allowed);
}
bool sample(const bento_imu_Sample_0_1& s) {
    for (float v : s.acceleration_m_s2) if (!field(s.valid & 1,v)) return false;
    for (float v : s.angular_velocity_rad_s) if (!field(s.valid & 2,v)) return false;
    float norm = 0;
    for (float v : s.orientation_xyzw) {
        if (!field(s.valid & 4,v)) return false;
        norm += v*v;
    }
    return s.valid <= 7 && (!(s.valid & 4) || std::abs(norm-1) <= 0.001F);
}
bool valid(const msg::Status& s) {
    return s.boot_nonce && s.state <= 5 && (s.owner_node_id == 255 ? !s.generation :
        s.owner_node_id <= 127 && s.generation);
}
}
