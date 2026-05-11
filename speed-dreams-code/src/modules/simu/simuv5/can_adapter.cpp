#include <net/if.h>
#include <linux/can.h>
#include <linux/can/raw.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <string.h>
#include <cstdint>
#include <algorithm>
#include <cstdio>
#include <cmath>

extern int can_socket;  // Dein Socket aus canadapter.h

void sendTelemetryToCAN(
    float speed_mps,
    float soc_pct,
    float cell_temp,
    float inv_temp,
    float power_kw,
    float starter_volt,
    float recu_pct)
{
    static int can_socket = -1;
    if (can_socket == -1) {
        can_socket = socket(PF_CAN, SOCK_RAW, CAN_RAW);
        if (can_socket < 0) {
            fprintf(stderr, "CAN socket failed\n");
            return;
        }
        struct ifreq ifr;
        strcpy(ifr.ifr_name, "can0");
        ioctl(can_socket, SIOCGIFINDEX, &ifr);

        struct sockaddr_can addr;
        addr.can_family = AF_CAN;
        addr.can_ifindex = ifr.ifr_ifindex;
        bind(can_socket, (struct sockaddr *)&addr, sizeof(addr));
    }

    struct can_frame frame;
    frame.can_dlc = 8;

    // 1. SOC: 0x0CF091FE (Bytes 0-1)
    frame.can_id = 0x0CF091FE | CAN_EFF_FLAG;
    memset(frame.data, 0, 8);
    uint16_t socRaw = (uint16_t)(soc_pct / 0.0015625f);  // soc=100% → 64000 = 0xFA00
    frame.data[0] = socRaw & 0xFF;         // Low-Byte
    frame.data[1] = (socRaw >> 8) & 0xFF;  // High-Byte
    write(can_socket, &frame, sizeof(frame));
    
    frame.can_id = 0xCFE6CFE | CAN_EFF_FLAG;
    memset(frame.data, 0, 8);

    // Byte 5 = Startbit 47: 12V Batterie, Skalierung *10, Offset +1V
    frame.data[5] = (uint8_t)std::max(0.0f, std::min(255.0f,
    std::round((starter_volt + 1.0f) * 10.0f)));

    // Byte 7 = Startbit 63: Speed in mph, 1 mph/bit
    float speed_mph = speed_mps * 3.6f;
    frame.data[7] = (uint8_t)std::max(0.0f, std::min(255.0f, speed_mph));

    write(can_socket, &frame, sizeof(frame));
    
    // 4. Cell Temp: 0x0CF092FE (Bytes 0-1)
    frame.can_id = 0x0CF092FE | CAN_EFF_FLAG;
    memset(frame.data, 0, 8);
    uint16_t cellRaw = (uint16_t)std::clamp(cell_temp / 0.03125f, 0.0f, 65535.0f);
    frame.data[0] = cellRaw & 0xFF;
    frame.data[1] = (cellRaw >> 8) & 0xFF;
    write(can_socket, &frame, sizeof(frame));

    // 5. Inverter Temp: 0x18FB72FE (Bytes 0-1)
    frame.can_id = 0x18FB72FE | CAN_EFF_FLAG;
    memset(frame.data, 0, 8);
    uint8_t invRaw = (uint8_t)std::clamp(inv_temp, 0.0f, 255.0f);
    frame.data[0] = invRaw;
    write(can_socket, &frame, sizeof(frame));

    // 6. Power kW: 0x2F0A209 (Bytes 6-7, signed Big Endian, *10)
    frame.can_id = 0x2F0A209 | CAN_EFF_FLAG;
    memset(frame.data, 0, 8);
    int16_t powerRaw = (int16_t)std::round(power_kw * 10.0f);
    frame.data[6] = (powerRaw >> 8) & 0xFF;
    frame.data[7] = powerRaw & 0xFF;
    write(can_socket, &frame, sizeof(frame));

    // 7. Recu: 0x2F0A200 (Bytes 6-7, Big Endian, Offset 2000, *20)
    frame.can_id = 0x2F0A200 | CAN_EFF_FLAG;
    memset(frame.data, 0, 8);
    uint16_t recuRaw = (uint16_t)(2000 + (recu_pct * 20.0f));
    frame.data[6] = (recuRaw >> 8) & 0xFF;
    frame.data[7] = recuRaw & 0xFF;
    write(can_socket, &frame, sizeof(frame));
}

