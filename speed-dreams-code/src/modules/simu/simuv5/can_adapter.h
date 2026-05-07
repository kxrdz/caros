// can_adapter.h
#pragma once

void sendTelemetryToCAN(
    float speed_mps,
    float soc_pct,
    float cell_temp,
    float inv_temp,
    float power_kw,
    float starter_volt,
    float recu_pct
);
// Kompatiblitäts-Wrapper für alten Aufruf in car.cpp
// Nutzt globalen EVState bis car.cpp migriert wird
extern EVState g_evState;

inline void sendTelemetryToCAN(float speed_mps, float rpm, float fuel_pct)
{
    sendTelemetryToCAN(
        speed_mps,
        fuel_pct,           // fuel_pct → SOC
        g_evState.cell_temp_c,
        g_evState.inv_temp_c,
        g_evState.power_kw,
        g_evState.starter_volt,
        g_evState.recu_pct
    );
}

