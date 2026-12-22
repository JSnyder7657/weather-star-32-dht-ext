#ifndef WS32_SHARED_H
#define WS32_SHARED_H

// User defined field of ESPNOW data in this example.
typedef struct {
    uint16_t seq_num;                     //Sequence number of ESPNOW data.
    uint16_t crc;                         //CRC16 value of ESPNOW data.
    uint32_t magic;                       //Magic number which is used to determine which device to send unicast ESPNOW data.
    uint32_t data_bits;                   //Real payload of ESPNOW data. (Contains humidity and temperature)
} __attribute__((packed)) espnow_data_t;

#endif