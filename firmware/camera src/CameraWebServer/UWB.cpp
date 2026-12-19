/*
DWM3000 tag/anchor for the ESP32-S3 CAM.
Driver code is ported from firmware/UWB src/Tag/main_tag_edit, and the anchor from
the Anchor class in firmware/UWB src/Node/Node.ino. Both are edits of
https://github.com/Circuit-Digest/ESP32-DWM3000-UWB-Indoor-RTLS-Tracker
Exchange: Poll(1) -> Response(2) -> Final(3) -> Report(4) -> Result(5, distance in mm)
*/
#include <Arduino.h>
#include <SPI.h>
#include "UWB.h"
#include "RobotOut.h"

namespace {

#define UWB_PERIOD_MS 50         // time between ranging exchanges (tag)
#define ANCHOR_TIMEOUT_MS 10     // anchor's max wait for the Final and the Result
#define TX_DONE_TIMEOUT_US 1000  // max wait for a frame to finish sending
#define UWB_TASK_STACK 4096
#define UWB_TASK_CORE 1
#define UWB_TASK_PRIORITY 1      // same as loop()

// Ranging configuration
#define TX_ANTENNA_DELAY 16350
#define FILTER_SIZE 5            // median filter window (readings)
#define MIN_DISTANCE 1
#define MAX_DISTANCE 1000.0
#define REPLY_TIMEOUT_MS 20      // max wait for each anchor reply

// DW3000 configuration
#define PMSC_STATE_IDLE 0x3
#define FCS_LEN 2
#define STDRD_SYS_CONFIG 0x188
#define SYS_STATUS_FRAME_RX_SUCC 0x2000
#define SYS_STATUS_RX_ERR 0x4279000
#define SYS_STATUS_FRAME_TX_SUCC 0x80
#define PREAMBLE_128 5
#define CHANNEL_5 0x0
#define PAC8 0x00
#define DATARATE_6_8MB 0x1
#define PHR_MODE_STANDARD 0x0
#define PHR_RATE_850KB 0x0
#define SPIRDY_MASK 0x80
#define RCINIT_MASK 0x100
#define BIAS_CTRL_BIAS_MASK 0x1F
#define GEN_CFG_AES_LOW_REG 0x00
#define GEN_CFG_AES_HIGH_REG 0x01
#define STS_CFG_REG 0x2
#define RX_TUNE_REG 0x3
#define EXT_SYNC_REG 0x4
#define DRX_REG 0x6
#define RF_CONF_REG 0x7
#define FS_CTRL_REG 0x9
#define AON_REG 0xA
#define OTP_IF_REG 0xB
#define PMSC_REG 0x11
#define PS_UNIT 15.6500400641025641   // ps
#define SPEED_OF_LIGHT 0.029979245800 // in centimetres per picosecond
#define NO_OFFSET 0x0
#define TIMESTAMP_MASK 0xFFFFFFFFFFULL // DW3000 timestamps are 40 bits

int ANTENNA_DELAY = TX_ANTENNA_DELAY;
int destination = 0x0;
int sender = 0x0;

int config[] = {
    CHANNEL_5,         // Channel
    PREAMBLE_128,      // Preamble Length
    9,                 // Preamble Code (Same for RX and TX!)
    PAC8,              // PAC
    DATARATE_6_8MB,    // Datarate
    PHR_MODE_STANDARD, // PHR Mode
    PHR_RATE_850KB     // PHR Rate
};

float distance_history[FILTER_SIZE] = {0};
int history_index = 0;
bool uwb_ready = false;

// ---------------- SPI interaction ----------------

unsigned int countBits(unsigned int number)
{
    return (int)log2(number) + 1;
}

uint32_t sendBytes(int b[], int lenB, int recLen)
{
    digitalWrite(UWB_PIN_CS, LOW);
    for (int i = 0; i < lenB; i++)
    {
        SPI.transfer(b[i]);
    }
    uint32_t val = 0, tmp;
    for (int i = 0; i < recLen; i++)
    {
        tmp = SPI.transfer(0x00);
        val |= tmp << (8 * i);
    }
    digitalWrite(UWB_PIN_CS, HIGH);
    return val;
}

uint32_t readOrWriteFullAddress(uint32_t base, uint32_t sub, uint32_t data, uint32_t dataLen, uint32_t readWriteBit)
{
    uint32_t header = 0x00;
    if (readWriteBit)
        header = header | 0x80;
    header = header | ((base & 0x1F) << 1);
    if (sub > 0)
    {
        header = header | 0x40;
        header = header << 8;
        header = header | ((sub & 0x7F) << 2);
    }
    uint32_t header_size = header > 0xFF ? 2 : 1;
    if (!readWriteBit)
    {
        int headerArr[2];
        if (header_size == 1)
        {
            headerArr[0] = header;
        }
        else
        {
            headerArr[0] = (header & 0xFF00) >> 8;
            headerArr[1] = header & 0xFF;
        }
        return sendBytes(headerArr, header_size, 4);
    }

    uint32_t payload_bytes = 0;
    if (dataLen == 0)
    {
        if (data > 0)
        {
            uint32_t payload_bits = countBits(data);
            payload_bytes = (payload_bits - (payload_bits % 8)) / 8;
            if ((payload_bits % 8) > 0)
            {
                payload_bytes++;
            }
        }
        else
        {
            payload_bytes = 1;
        }
    }
    else
    {
        payload_bytes = dataLen;
    }
    int payload[2 + 4] = {0};
    if (header_size == 1)
    {
        payload[0] = header;
    }
    else
    {
        payload[0] = (header & 0xFF00) >> 8;
        payload[1] = header & 0xFF;
    }
    for (uint32_t i = 0; i < payload_bytes; i++)
    {
        payload[header_size + i] = (data >> i * 8) & 0xFF;
    }
    // Note: the original sends 2 + payload_bytes regardless of header size; kept as-is
    // because the anchor/tag pair was validated with this behavior.
    return sendBytes(payload, 2 + payload_bytes, 0);
}

uint32_t write(int base, int sub, uint32_t data, int dataLen)
{
    return readOrWriteFullAddress(base, sub, data, dataLen, 1);
}

uint32_t write(int base, int sub, uint32_t data)
{
    return readOrWriteFullAddress(base, sub, data, 0, 1);
}

uint32_t read(int base, int sub)
{
    return readOrWriteFullAddress(base, sub, 0, 0, 0);
}

uint8_t read8bit(int base, int sub)
{
    return (uint8_t)(read(base, sub) >> 24);
}

uint32_t readOTP(uint8_t addr)
{
    write(OTP_IF_REG, 0x04, addr);
    write(OTP_IF_REG, 0x08, 0x02);
    return read(OTP_IF_REG, 0x10);
}

void setBit(int reg_addr, int sub_addr, int shift, bool b)
{
    uint8_t tmpByte = read8bit(reg_addr, sub_addr);
    if (b)
        bitSet(tmpByte, shift);
    else
        bitClear(tmpByte, shift);
    write(reg_addr, sub_addr, tmpByte);
}

void writeFastCommand(int cmd)
{
    int header = 0x1 | ((cmd & 0x1F) << 1) | 0x80;
    int header_arr[] = {header};
    sendBytes(header_arr, 1, 0);
}

// ---------------- Chip status / control ----------------

void forceIdle() { writeFastCommand(0x00); } // TXRXOFF
void standardTX() { writeFastCommand(0x01); }
void TXInstantRX() { writeFastCommand(0x0C); }

void clearSystemStatus()
{
    write(GEN_CFG_AES_LOW_REG, 0x44, 0x3F7FFFFF);
}

bool checkForDevID()
{
    uint32_t res = read(GEN_CFG_AES_LOW_REG, NO_OFFSET);
    if (res != 0xDECA0302 && res != 0xDECA0312)
    {
        Serial.printf("[UWB] DEV_ID is wrong: 0x%08lX\n", (unsigned long)res);
        return false;
    }
    return true;
}

bool checkForIDLE()
{
    return (read(0x0F, 0x30) >> 16 & PMSC_STATE_IDLE) == PMSC_STATE_IDLE ||
           (read(0x00, 0x44) >> 16 & (SPIRDY_MASK | RCINIT_MASK)) == (SPIRDY_MASK | RCINIT_MASK);
}

bool waitForIDLE(int attempts)
{
    for (int i = 0; i < attempts; i++)
    {
        if (checkForIDLE())
            return true;
        delay(100);
    }
    return false;
}

void clearAONConfig()
{
    write(AON_REG, NO_OFFSET, 0x00, 2);
    write(AON_REG, 0x14, 0x00, 1);
    write(AON_REG, 0x04, 0x00, 1);
    write(AON_REG, 0x04, 0x02);
    delay(1);
}

void softReset()
{
    clearAONConfig();
    write(PMSC_REG, 0x04, 0x1);
    write(PMSC_REG, 0x00, 0x00, 2);
    delay(100);
    write(PMSC_REG, 0x00, 0xFFFF);
    write(PMSC_REG, 0x04, 0x00, 1);
}

void hardReset()
{
    if (UWB_PIN_RST < 0)
        return;
    pinMode(UWB_PIN_RST, OUTPUT);
    digitalWrite(UWB_PIN_RST, LOW);
    delay(10);
    pinMode(UWB_PIN_RST, INPUT); // release; never drive RSTn high
}

void setTXAntennaDelay(int d)
{
    ANTENNA_DELAY = d;
    write(0x01, 0x04, d);
}

int receivedFrameSucc()
{
    int sys_stat = read(GEN_CFG_AES_LOW_REG, 0x44);
    if ((sys_stat & SYS_STATUS_RX_ERR) > 0)
        return 2;
    if ((sys_stat & SYS_STATUS_FRAME_RX_SUCC) > 0)
        return 1;
    return 0;
}

int sentFrameSucc()
{
    int sys_stat = read(GEN_CFG_AES_LOW_REG, 0x44);
    return (sys_stat & SYS_STATUS_FRAME_TX_SUCC) == SYS_STATUS_FRAME_TX_SUCC;
}

unsigned long long readRXTimestamp()
{
    uint32_t ts_low = read(0x0C, 0x00);
    unsigned long long ts_high = read(0x0C, 0x04) & 0xFF;
    return (ts_high << 32) | ts_low;
}

unsigned long long readTXTimestamp()
{
    unsigned long long ts_low = read(0x00, 0x74);
    unsigned long long ts_high = read(0x00, 0x78) & 0xFF;
    return (ts_high << 32) + ts_low;
}

void setMode(int mode)
{
    write(0x14, 0x00, mode & 0x7);
}

void setFrameLength(int frameLen)
{
    frameLen = frameLen + FCS_LEN;
    int curr_cfg = read(0x00, 0x24);
    int tmp_cfg = (curr_cfg & 0xFFFFFC00) | frameLen;
    write(GEN_CFG_AES_LOW_REG, 0x24, tmp_cfg);
}

// ---------------- Double-sided ranging ----------------

void ds_sendFrame(int stage)
{
    setMode(1);
    write(0x14, 0x01, sender & 0xFF);
    write(0x14, 0x02, destination & 0xFF);
    write(0x14, 0x03, stage & 0x7);
    setFrameLength(4);
    TXInstantRX();

    // callers read the TX timestamp next, which is only valid once sent
    uint32_t start = micros();
    while (!sentFrameSucc())
    {
        if (micros() - start > TX_DONE_TIMEOUT_US)
        {
            Serial.println("[UWB] Could not send frame");
            return;
        }
    }
}

// Payloads are written with length 4: with length 0, write() only sends the
// bytes the value needs, leaving stale bytes in the TX buffer.
void ds_sendRTInfo(int t_roundB, int t_replyB)
{
    setMode(1);
    write(0x14, 0x01, sender & 0xFF);
    write(0x14, 0x02, destination & 0xFF);
    write(0x14, 0x03, 4);
    write(0x14, 0x04, t_roundB, 4);
    write(0x14, 0x08, t_replyB, 4);
    setFrameLength(12);
    TXInstantRX(); // listens again once sent (for the Result)
}

void ds_sendResult(uint32_t dist_mm)
{
    setMode(1);
    write(0x14, 0x01, sender & 0xFF);
    write(0x14, 0x02, destination & 0xFF);
    write(0x14, 0x03, 5);
    write(0x14, 0x04, dist_mm, 4);
    setFrameLength(8);
    standardTX();
}

int getDestinationID()
{
    return read(0x12, 0x02) & 0xFF;
}

void standardRX() { writeFastCommand(0x02); }

void ds_sendErrorFrame()
{
    setMode(7);
    setFrameLength(3);
    standardTX();
}

int ds_getStage()
{
    return read(0x12, 0x03) & 0b111;
}

bool ds_isErrorFrame()
{
    return ((read(0x12, 0x00) & 0x7) == 7);
}

int ds_processRTInfo(int t_roundA, int t_replyA, int t_roundB, int t_replyB)
{
    // From "An alternative double-sided two-way ranging method":
    //   T_f = ((R_a * R_b) - (D_a * D_b)) / (R_a + D_a + R_b + D_b)
    int64_t Ra = t_roundA, Rb = t_roundB;
    int64_t Da = t_replyA, Db = t_replyB;
    int64_t denom = Ra + Da + Rb + Db;
    if (denom == 0)
        return 0;
    return (int)(((Ra * Rb) - (Da * Db)) / denom);
}

double convertToCM(int DWM3000_ps_units)
{
    return (double)DWM3000_ps_units * PS_UNIT * SPEED_OF_LIGHT;
}

// ---------------- Chip setup ----------------

void writeSysConfig()
{
    int usr_cfg = (STDRD_SYS_CONFIG & 0xFFF) | (config[5] << 3) | (config[6] << 4);
    write(GEN_CFG_AES_LOW_REG, 0x10, usr_cfg);

    int otp_write = 0x1400;
    if (config[1] >= 256)
        otp_write |= 0x04;

    write(OTP_IF_REG, 0x08, otp_write);
    write(DRX_REG, 0x00, 0x00, 1);
    write(DRX_REG, 0x0, config[3]);
    write(STS_CFG_REG, 0x0, 64 / 8 - 1);
    write(GEN_CFG_AES_LOW_REG, 0x29, 0x00, 1);
    write(DRX_REG, 0x0C, 0xAF5F584C);

    int chan_ctrl_val = read(GEN_CFG_AES_HIGH_REG, 0x14);
    chan_ctrl_val &= (~0x1FFF);
    chan_ctrl_val |= config[0];
    chan_ctrl_val |= 0x1F00 & (config[2] << 8);
    chan_ctrl_val |= 0xF8 & (config[2] << 3);
    chan_ctrl_val |= 0x06 & (0x01 << 1);
    write(GEN_CFG_AES_HIGH_REG, 0x14, chan_ctrl_val);

    int tx_fctrl_val = read(GEN_CFG_AES_LOW_REG, 0x24);
    tx_fctrl_val |= (config[1] << 12);
    tx_fctrl_val |= (config[4] << 10);
    write(GEN_CFG_AES_LOW_REG, 0x24, tx_fctrl_val);
    write(DRX_REG, 0x02, 0x81);

    int rf_tx_ctrl_2 = 0x1C071134;
    int pll_conf = 0x0F3C;
    if (config[0])
    {
        rf_tx_ctrl_2 &= ~0x00FFFF;
        rf_tx_ctrl_2 |= 0x000001;
        pll_conf &= 0x00FF;
        pll_conf |= 0x001F;
    }

    write(RF_CONF_REG, 0x1C, rf_tx_ctrl_2);
    write(FS_CTRL_REG, 0x00, pll_conf);
    write(RF_CONF_REG, 0x51, 0x14);
    write(RF_CONF_REG, 0x1A, 0x0E);
    write(FS_CTRL_REG, 0x08, 0x81);
    write(GEN_CFG_AES_LOW_REG, 0x44, 0x02);
    write(PMSC_REG, 0x04, 0x300200);
    write(PMSC_REG, 0x08, 0x0138);

    bool pll_locked = false;
    for (int i = 0; i < 100; i++)
    {
        if (read(GEN_CFG_AES_LOW_REG, 0x0) & 0x2)
        {
            pll_locked = true;
            break;
        }
    }
    Serial.println(pll_locked ? "[UWB] PLL locked" : "[UWB] ERROR: couldn't lock PLL");

    int otp_val = read(OTP_IF_REG, 0x08);
    otp_val |= 0x40;
    if (config[0])
        otp_val |= 0x2000;
    write(OTP_IF_REG, 0x08, otp_val);
    write(RX_TUNE_REG, 0x19, 0xF0);

    int ldo_ctrl_val = read(RF_CONF_REG, 0x48);
    int tmp_ldo = (0x105 | 0x100 | 0x4 | 0x1);
    write(RF_CONF_REG, 0x48, tmp_ldo);
    write(EXT_SYNC_REG, 0x0C, 0x020000);
    read(0x04, 0x0C);
    delay(20);
    write(EXT_SYNC_REG, 0x0C, 0x11);

    bool pgf_ok = false;
    for (int i = 0; i < 100; i++)
    {
        if (read(EXT_SYNC_REG, 0x20))
        {
            pgf_ok = true;
            break;
        }
        delay(10);
    }
    Serial.println(pgf_ok ? "[UWB] PGF calibration complete" : "[UWB] ERROR: PGF calibration failed");

    write(EXT_SYNC_REG, 0x0C, 0x00);
    write(EXT_SYNC_REG, 0x20, 0x01);

    if (read(EXT_SYNC_REG, 0x14) == 0x1fffffff)
        Serial.println("[UWB] ERROR: PGF_CAL failed in stage I");
    if (read(EXT_SYNC_REG, 0x1C) == 0x1fffffff)
        Serial.println("[UWB] ERROR: PGF_CAL failed in stage Q");

    write(RF_CONF_REG, 0x48, ldo_ctrl_val);
    write(0x0E, 0x02, 0x01);
    setTXAntennaDelay(ANTENNA_DELAY);
}

bool initChip()
{
    if (!checkForDevID())
        return false;

    setBit(GEN_CFG_AES_LOW_REG, 0x10, 4, true);

    if (!waitForIDLE(10))
        return false;
    softReset();
    delay(200);
    if (!waitForIDLE(10))
        return false;

    uint32_t ldo_low = readOTP(0x04);
    uint32_t ldo_high = readOTP(0x05);
    uint32_t bias_tune = readOTP(0xA);
    bias_tune = (bias_tune >> 16) & BIAS_CTRL_BIAS_MASK;
    if (ldo_low != 0 && ldo_high != 0 && bias_tune != 0)
    {
        write(0x11, 0x1F, bias_tune);
        write(0x0B, 0x08, 0x0100);
    }

    int xtrim_value = readOTP(0x1E);
    xtrim_value = xtrim_value == 0 ? 0x2E : xtrim_value;
    write(FS_CTRL_REG, 0x14, xtrim_value);

    writeSysConfig();
    write(0x00, 0x3C, 0xFFFFFFFF);
    write(0x00, 0x40, 0xFFFF);
    write(0x0A, 0x00, 0x000900, 3);

    write(0x3, 0x1C, 0x10000240);
    write(0x3, 0x20, 0x1B6DA489);
    write(0x3, 0x38, 0x0001C0FD);
    write(0x3, 0x3C, 0x0001C43E);
    write(0x3, 0x40, 0x0001C6BE);
    write(0x3, 0x44, 0x0001C77E);
    write(0x3, 0x48, 0x0001CF36);
    write(0x3, 0x4C, 0x0001CFB5);
    write(0x3, 0x50, 0x0001CFF5);
    write(0x3, 0x18, 0xE5E5);
    read(0x4, 0x20);
    write(0x6, 0x0, 0x81101C);
    write(0x07, 0x34, 0x4);
    write(0x07, 0x48, 0x14);
    write(0x07, 0x1A, 0x0E);
    write(0x07, 0x1C, 0x1C071134);
    write(0x09, 0x00, 0x1F3C);
    write(0x09, 0x80, 0x81);
    write(0x11, 0x04, 0xB40200);
    write(0x11, 0x08, 0x80030738);
    return true;
}

// ---------------- Filtering ----------------

bool isValidDistance(float d)
{
    return d >= MIN_DISTANCE && d <= MAX_DISTANCE;
}

float updateFilteredDistance(float d)
{
    distance_history[history_index] = d;
    history_index = (history_index + 1) % FILTER_SIZE;

    float valid[FILTER_SIZE];
    int n = 0;
    for (int i = 0; i < FILTER_SIZE; i++)
    {
        if (isValidDistance(distance_history[i]))
            valid[n++] = distance_history[i];
    }
    if (n == 0)
        return 0;

    // insertion sort, then median
    for (int i = 1; i < n; i++)
    {
        float v = valid[i];
        int j = i - 1;
        while (j >= 0 && valid[j] > v)
        {
            valid[j + 1] = valid[j];
            j--;
        }
        valid[j + 1] = v;
    }
    return (n % 2 == 0) ? (valid[n / 2 - 1] + valid[n / 2]) / 2.0f : valid[n / 2];
}

// ---------------- Statistics ----------------
// Instead of one line per failure, a summary is printed every UWB_STATS_PERIOD_MS.
// Set UWB_VERBOSE to 1 to also print each failure as it happens.

#define UWB_STATS_PERIOD_MS 1000
#define UWB_VERBOSE 0

enum Reply { RESPONSE = 0, REPORT = 1 };
const char *REPLY_NAME[] = {"response", "report"};

struct Stats
{
    uint32_t attempts = 0;
    uint32_t ok = 0;
    uint32_t timeout[2] = {0, 0};   // no frame within REPLY_TIMEOUT_MS
    uint32_t rx_err[2] = {0, 0};    // receiver error (corrupted frame)
    uint32_t bad_frame[2] = {0, 0}; // error frame or unexpected stage
    uint32_t out_of_range = 0;      // exchange finished but distance was invalid
    uint32_t slowest_us[2] = {0, 0};
} stats;
uint32_t stats_start_ms = 0;

void printStatsIfDue()
{
    uint32_t now = millis();
    if (now - stats_start_ms < UWB_STATS_PERIOD_MS)
        return;
    Serial.printf("[UWB] %lums: tries=%lu ok=%lu | resp: timeout=%lu rx_err=%lu bad=%lu slowest=%.1fms"
                  " | report: timeout=%lu rx_err=%lu bad=%lu slowest=%.1fms | out_of_range=%lu\n",
                  (unsigned long)(now - stats_start_ms),
                  (unsigned long)stats.attempts, (unsigned long)stats.ok,
                  (unsigned long)stats.timeout[RESPONSE], (unsigned long)stats.rx_err[RESPONSE],
                  (unsigned long)stats.bad_frame[RESPONSE], stats.slowest_us[RESPONSE] / 1000.0f,
                  (unsigned long)stats.timeout[REPORT], (unsigned long)stats.rx_err[REPORT],
                  (unsigned long)stats.bad_frame[REPORT], stats.slowest_us[REPORT] / 1000.0f,
                  (unsigned long)stats.out_of_range);
    stats = Stats();
    stats_start_ms = now;
}

// Waits for a frame. Returns 1 on a good frame, 2 on receiver error, 0 on timeout.
// elapsed_us is set to how long the wait took.
int waitForFrame(uint32_t timeout_ms, uint32_t &elapsed_us)
{
    uint32_t start = micros();
    while (micros() - start < timeout_ms * 1000)
    {
        int status = receivedFrameSucc();
        if (status)
        {
            elapsed_us = micros() - start;
            clearSystemStatus();
            return status;
        }
        vTaskDelay(1); // let loop() run while waiting
    }
    elapsed_us = micros() - start;
    return 0;
}

// Waits for the anchor's reply with the expected stage. On failure, resets the radio.
bool awaitStage(int expected_stage, Reply which)
{
    uint32_t elapsed_us = 0;
    int status = waitForFrame(REPLY_TIMEOUT_MS, elapsed_us);
    if (status == 1 && !ds_isErrorFrame() && ds_getStage() == expected_stage)
    {
        if (elapsed_us > stats.slowest_us[which])
            stats.slowest_us[which] = elapsed_us;
        return true;
    }

    const char *what = REPLY_NAME[which];
    if (status == 0)
    {
        stats.timeout[which]++;
        if (UWB_VERBOSE)
            Serial.printf("[UWB] timeout waiting for %s\n", what);
    }
    else if (status == 2)
    {
        stats.rx_err[which]++;
        if (UWB_VERBOSE)
            Serial.printf("[UWB] receiver error waiting for %s\n", what);
    }
    else if (ds_isErrorFrame())
    {
        stats.bad_frame[which]++;
        if (UWB_VERBOSE)
            Serial.printf("[UWB] error frame from anchor instead of %s\n", what);
    }
    else
    {
        stats.bad_frame[which]++;
        if (UWB_VERBOSE)
            Serial.printf("[UWB] unexpected stage %d instead of %s\n", ds_getStage(), what);
        ds_sendErrorFrame(); // tell the anchor to reset
        delay(1);
    }

    forceIdle();
    clearSystemStatus();
    return false;
}

// One complete exchange (tag side)
bool rangeOnce(float &raw_cm, float &filtered_cm)
{
    // Poll (stage 1)
    clearSystemStatus();
    ds_sendFrame(1);
    unsigned long long poll_tx = readTXTimestamp();

    // Response (stage 2)
    if (!awaitStage(2, RESPONSE))
        return false;
    unsigned long long resp_rx = readRXTimestamp();

    // Final (stage 3)
    ds_sendFrame(3);
    unsigned long long final_tx = readTXTimestamp();
    int t_roundA = (int)((resp_rx - poll_tx) & TIMESTAMP_MASK);
    int t_replyA = (int)((final_tx - resp_rx) & TIMESTAMP_MASK);

    // Report (stage 4) carries the anchor's t_roundB and t_replyB
    if (!awaitStage(4, REPORT))
        return false;

    int ranging_time = ds_processRTInfo(t_roundA, t_replyA, read(0x12, 0x04), read(0x12, 0x08));
    raw_cm = convertToCM(ranging_time);
    if (!isValidDistance(raw_cm))
        stats.out_of_range++;
    filtered_cm = updateFilteredDistance(raw_cm);
    if (filtered_cm <= 0)
        return false;

    ds_sendResult((uint32_t)(filtered_cm * 10 + 0.5f)); // Result (mm), no reply
    return true;
}

// ---------------- Anchor ----------------

#define WAIT_FOREVER 0

struct AnchorStats
{
    uint32_t polls = 0;
    uint32_t reports = 0;
    uint32_t no_final = 0;
    uint32_t results = 0;
} astats;
uint32_t astats_start_ms = 0;

void printAnchorStatsIfDue()
{
    uint32_t now = millis();
    if (now - astats_start_ms < UWB_STATS_PERIOD_MS)
        return;
    Serial.printf("[UWB] %lums: polls=%lu reports=%lu no_final=%lu results=%lu\n",
                  (unsigned long)(now - astats_start_ms),
                  (unsigned long)astats.polls, (unsigned long)astats.reports,
                  (unsigned long)astats.no_final, (unsigned long)astats.results);
    astats = AnchorStats();
    astats_start_ms = now;
}

// Set when a Poll arrives mid-exchange (the tag restarted); it's still in the RX buffer
bool pending_poll = false;

// Waits for a frame with the expected stage addressed to this anchor, skipping others.
// Returns false on timeout (receiver re-armed) or when a Poll arrives instead.
bool anchorAwait(int expected_stage, uint32_t timeout_ms)
{
    if (pending_poll && expected_stage == 1)
    {
        pending_poll = false;
        return true;
    }

    uint32_t start = millis();
    for (;;)
    {
        int status = receivedFrameSucc();
        if (status)
        {
            clearSystemStatus();
            if (status == 1 && !ds_isErrorFrame() && getDestinationID() == UWB_ANCHOR_ID)
            {
                int stage = ds_getStage();
                if (stage == expected_stage)
                    return true;
                if (stage == 1)
                {
                    pending_poll = true;
                    return false;
                }
            }
            standardRX(); // not for us, or receiver error: keep listening
        }
        if (timeout_ms != WAIT_FOREVER && millis() - start > timeout_ms)
        {
            forceIdle();
            standardRX();
            return false;
        }
        vTaskDelay(1);
    }
}

// One complete exchange (anchor side)
void anchorExchange()
{
    anchorAwait(1, WAIT_FOREVER); // Poll
    astats.polls++;
    unsigned long long poll_rx = readRXTimestamp();
    ds_sendFrame(2); // Response, then listens for the Final
    unsigned long long resp_tx = readTXTimestamp();

    if (!anchorAwait(3, ANCHOR_TIMEOUT_MS))
    {
        astats.no_final++;
        return;
    }
    unsigned long long final_rx = readRXTimestamp();
    ds_sendRTInfo((int)(final_rx - resp_tx), (int)(resp_tx - poll_rx)); // Report
    astats.reports++;

    if (anchorAwait(5, ANCHOR_TIMEOUT_MS))
    {
        uint32_t dist_mm = read(0x12, 0x04);
        if (dist_mm > 0 && dist_mm <= MAX_DISTANCE * 10)
        {
            astats.results++;
            ROBOT_PRINTF("UWB:%.1f\n", dist_mm / 10.0f);
        }
        standardRX();
    }
}

} // namespace

bool uwb_setup()
{
    pinMode(UWB_PIN_CS, OUTPUT);
    digitalWrite(UWB_PIN_CS, HIGH);
    SPI.begin(UWB_PIN_SCK, UWB_PIN_MISO, UWB_PIN_MOSI, -1);
    delay(5);

    hardReset();
    delay(200);

    if (!checkForDevID())
    {
        Serial.println("[UWB] ERROR: no SPI connection to DWM3000 (check wiring/power)");
        return false;
    }
    if (!waitForIDLE(10))
    {
        Serial.println("[UWB] ERROR: chip never reached IDLE");
        return false;
    }
    softReset();
    delay(200);
    if (!waitForIDLE(10))
    {
        Serial.println("[UWB] ERROR: chip not IDLE after soft reset");
        return false;
    }
    if (!initChip())
    {
        Serial.println("[UWB] ERROR: init failed");
        return false;
    }

    write(0x05, 0x08, 0xF0); // setupGPIO
    setTXAntennaDelay(TX_ANTENNA_DELAY);
#if UWB_ROLE == UWB_ROLE_TAG
    sender = UWB_TAG_ID;
    destination = UWB_ANCHOR_ID;
#else
    sender = UWB_ANCHOR_ID;
    destination = UWB_TAG_ID;
#endif

    write(RF_CONF_REG, 0x1C, 0x34); // configureAsTX
    write(GEN_CFG_AES_HIGH_REG, 0x0C, 0xFDFDFDFD);
    clearSystemStatus();

    Serial.printf("[UWB] ready as %s (tag %d, anchor %d, antenna delay %d)\n",
                  UWB_ROLE == UWB_ROLE_TAG ? "tag" : "anchor",
                  UWB_TAG_ID, UWB_ANCHOR_ID, ANTENNA_DELAY);
    uwb_ready = true;
    return true;
}

#if UWB_ROLE == UWB_ROLE_TAG
static void uwbTask(void *)
{
    TickType_t last_wake = xTaskGetTickCount();
    for (;;)
    {
        float raw_cm = 0, cm = 0;
        stats.attempts++;
        if (rangeOnce(raw_cm, cm))
        {
            stats.ok++;
            ROBOT_PRINTF("UWB:%.1f\n", cm);
#if DEBUG_TO_SERIAL_MONITOR
            ROBOT_PRINTF("  (raw %.1f cm)\n", raw_cm);
#endif
        }
        printStatsIfDue();
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(UWB_PERIOD_MS));
    }
}
#else
static void uwbTask(void *)
{
    clearSystemStatus();
    standardRX();
    for (;;)
    {
        anchorExchange();
        printAnchorStatsIfDue();
    }
}
#endif

void uwb_start_task()
{
    if (!uwb_ready)
        return;
    xTaskCreatePinnedToCore(uwbTask, "uwb", UWB_TASK_STACK, NULL,
                            UWB_TASK_PRIORITY, NULL, UWB_TASK_CORE);
}
