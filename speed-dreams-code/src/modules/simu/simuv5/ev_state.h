#pragma once
#include <cmath>
#include <algorithm>  // für std::min / std::max
#include <car.h>
#include "sim.h"
#include <linux/joystick.h>
// C++14-kompatibler clamp-Ersatz
template<typename T>
inline T ev_clamp(T val, T lo, T hi) {
    return std::max(lo, std::min(val, hi));
}

struct EVState {
    float soc_pct      = 100.0f;
    float cell_temp_c  = 298.0f;
    float inv_temp_c   = 65.0f;
    float starter_volt = 12.5f;
    float power_kw     = 0.0f;
    float accel = 0.0f;
    float recu_pct     = 0.0f;
    float regen_decel_ms2 = 0.0f;
    float m_Pedal_Speed_Neutral = 0.0f;
    float m_Pedal_Gamma_Speed = 1.6f;
    float m_Pedal_Gamma_Recu = 1.2f;
    float m_LiftOffRegen = 0.0f;
    bool m_PaddleUpPrev = false;
    bool m_PaddleDownPrev = false;
    static constexpr float REGEN_MIN  = 0.0f;
    static constexpr float REGEN_MAX  = 0.3f;
    static constexpr float REGEN_STEP = 0.03f;
    const float MAX_RECU_KW = 50.0f;
    const float COAST_THRESH = 0.05f;
    const float MIN_RECU_SPEED_MS = 1.0f; 
    const float MAX_POWER_KW    = 208.0f;   // Tesla Model 3 SR Maxleistung
    const float weight_pedal_speed_neutral = m_Pedal_Speed_Neutral * recu_pct; 
    const float CAPACITY_KWH = 57.5f;  // Tesla Model 3 SR Netto-Kapazität
    const float MASS_KG = 1800.0f;

        // ── SDL Joystick ─────────────────────────────────────────────────────────

    int  m_JoyFd    = -1;
    
    EVState();
    ~EVState();

    void update(const tCar* car, float dt)
{
    if (!car || dt <= 0.0f) return;
    float speed_ms = std::sqrt(
        (float)(car->DynGCg.vel.x * car->DynGCg.vel.x) +
        (float)(car->DynGCg.vel.y * car->DynGCg.vel.y)
    );

    if (m_JoyFd >= 0) {
        struct js_event e;
        while (read(m_JoyFd, &e, sizeof(e)) == sizeof(e)) {
            if (e.type == JS_EVENT_BUTTON) {
                if (e.number == 6 && e.value == 1)
                    m_LiftOffRegen = std::min(m_LiftOffRegen + REGEN_STEP, REGEN_MAX);
                if (e.number == 7 && e.value == 1)
                    m_LiftOffRegen = std::max(m_LiftOffRegen - REGEN_STEP, REGEN_MIN);
                m_LiftOffRegen = std::round(m_LiftOffRegen * 100.0f) / 100.0f;
            }
        }
    }

    m_Pedal_Speed_Neutral = m_LiftOffRegen;
    float recu_power = 0.0f;

    // Maximalwert begrenzen
    recu_power = std::min(recu_power, MAX_RECU_KW);
    recu_pct = (recu_power / MAX_RECU_KW) * 100.0f;

    regen_decel_ms2 = (recu_power * 1000.0f) / (MASS_KG * std::max(speed_ms, 1.0f));
    regen_decel_ms2 = ev_clamp(regen_decel_ms2, 0.0f, 3.5f); 
    accel = car->ctrl ? (float)car->ctrl->accelCmd : 0.0f;
    

   // drive_power = accel >= weight_pedal_speed_neutral ?  MAX_POWER_KW * std::pow((accel - weight_pedal_speed_neutral) / (1.0 - weight_pedal_speed_neutral),m_Pedal_Gamma_Speed) : -MAX_RECU_KW * recu_pct * std::pow(1.0 - (accel / weight_pedal_speed_neutral), m_Pedal_Gamma_Recu);
    
    float drive_power = 0.0f;
    float recu_max = (m_LiftOffRegen / REGEN_MAX) * MAX_RECU_KW;
    
    if (accel >= m_Pedal_Speed_Neutral) {
    // Gas: von m_Pedal_Speed_Neutral bis 1.0 → 0 bis MAX_POWER_KW
        drive_power = MAX_POWER_KW * std::pow(
        (accel - m_Pedal_Speed_Neutral) / (1.0f - m_Pedal_Speed_Neutral),
        m_Pedal_Gamma_Speed);
    } else {
    // Reku: von m_Pedal_Speed_Neutral bis 0.0 → 0 bis MAX_RECU_KW
        drive_power = -recu_max * std::pow(
        1.0f - (accel / std::max(m_Pedal_Speed_Neutral, 0.001f)),
        m_Pedal_Gamma_Recu);
    }

    if (speed_ms < 0.5f) {
        drive_power *= (speed_ms / 0.5f);
    }




    // Nettoleistung    power_kw = drive_power - recu_power;
    if(speed_ms > 0.2f){
        power_kw = drive_power;
    }else{
	power_kw = 0;
    }


    float eta_drive = 0.90f;
    float eta_inv   = 0.95f;

    float batt_power_kw = power_kw > 0.0f ? power_kw / (eta_drive * eta_inv) : power_kw;
    if (power_kw >= 0.0f) {
        batt_power_kw = power_kw / (eta_drive * eta_inv);
    } else {
        batt_power_kw = power_kw * (eta_drive * eta_inv);
    }

    // optional: Vollgas bei sehr niedriger Geschwindigkeit etwas entschärfen
    if (speed_ms < 5.0f && batt_power_kw > 0.0f)
    batt_power_kw *= 0.85f;

    soc_pct -= ((batt_power_kw * dt / 3600.0f) / CAPACITY_KWH * 100.0f) / 4;
    soc_pct = ev_clamp(soc_pct, 0.0f, 100.0f);

    const float ambientTemp = 25.0f;

    // einfache Verlustleistung aus elektrischer Leistung
    float P_inv_loss = std::abs(power_kw) * 0.03f;   // 3% Verlust
    float P_cell_loss = std::abs(batt_power_kw) * 0.01f; // Batterie heizt weniger stark

    // thermische Trägheit und Abkühlung
    const float C_th_inv = 10000.0f;
    const float C_th_cell = 18000.0f;
    const float tau_cool_inv = 1200.0f;
    const float tau_cool_cell = 2400.0f;

    // Inverter
    inv_temp_c += (P_inv_loss / C_th_inv) * dt;
    inv_temp_c -= ((inv_temp_c - ambientTemp) / tau_cool_inv) * dt;
    inv_temp_c = ev_clamp(inv_temp_c, 65.0f, 105.0f);

    // Batterie
    cell_temp_c += (P_cell_loss / C_th_cell) * dt;
    cell_temp_c -= ((cell_temp_c - ambientTemp) / tau_cool_cell) * dt;
    cell_temp_c = ev_clamp(cell_temp_c, 298.0f, 340.0f);

    starter_volt = 12.6f - (accel * 0.4f) + (recu_power / MAX_RECU_KW * 0.2f);
    starter_volt = ev_clamp(starter_volt, 11.5f, 13.0f);
}
};

