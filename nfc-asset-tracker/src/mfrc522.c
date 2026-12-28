#include "mfrc522.h"

#include "driver/spi_master.h"
#include "freertos/queue.h"
#include "driver/gpio.h"

#define RFID_PIN_CS     GPIO_NUM_15
#define RFID_PIN_MISO   GPIO_NUM_12
#define RFID_PIN_MOSI   GPIO_NUM_13
#define RFID_PIN_SCLK   GPIO_NUM_14
#define RFID_PIN_IRQ    0
#define RFID_PIN_RST    0
#define RFID_SPI_HOST   SPI2_HOST

#define SPI_CLOCK_HZ    1000000     // Up to 10MHz is supported
#define SPI_BUF_SIZE    32
#define SPI_MAX_LEN     64

typedef struct {
    QueueHandle_t queue;
} rfid_input_t;

typedef struct {
    uint64_t uuid;
    char *name;
} rfid_data_t;

// This task is the only one reading from spi
static spi_device_handle_t spi_handle;

uint8_t tx_buf[SPI_MAX_LEN];
uint8_t rx_buf[SPI_MAX_LEN];

static int spi_write_multi(uint8_t addr, uint8_t *buf, uint8_t num_bytes) {
    if (!buf) return -1;
    if (num_bytes > SPI_MAX_LEN) return -2;

    tx_buf[0] = ((addr & 0x3F) << 1U);

    for (int i = 0; i < num_bytes; ++i) {
        tx_buf[i + 1] = buf[i];
    }

    spi_transaction_t spi_package = {
        .length    = (num_bytes + 1) * 8,
        .tx_buffer = tx_buf,
        .rx_buffer = rx_buf,
    };

    ESP_ERROR_CHECK(spi_device_polling_transmit(spi_handle, &spi_package));
    return 0;
}

static int spi_read_multi(uint8_t addr, uint8_t num_bytes) {
    if (!buf) return -1;
    if (num_bytes > SPI_MAX_LEN) return -2;

    tx_buf[0] = (1U << 7) | ((addr & 0x3F) << 1U);

    rx_buf[0] = 0U;
    for (int i = 1; i < num_bytes; ++i) {
        rx_buf[i] = 0U;
        tx_buf[i] = 0U;
    }

    spi_transaction_t spi_package = {
        .length    = (num_bytes + 1) * 8,
        .tx_buffer = tx_buf,
        .rx_buffer = rx_buf,
    };

    ESP_ERROR_CHECK(spi_device_polling_transmit(spi_handle, &spi_package));
    return 0;
}

static int spi_read_reg(uint8_t addr, uint8_t *data) {
    if (!data) return -1;

    uint8_t reg_tx_buf[2] = {(1U << 7) | ((addr & 0x3F) << 1U), 0U};
    uint8_t reg_rx_buf[2] = 0;

    spi_transaction_t spi_package = {
        .length    = 2 * 8,
        .tx_buffer = reg_tx_buf,
        .rx_buffer = reg_rx_buf,
    };

    ESP_ERROR_CHECK(spi_device_polling_transmit(spi_handle, &spi_package));
    *data = reg_rx_buf[1];
    return 0;
}

static int spi_write_reg(uint8_t addr, uint8_t data) {

    uint8_t reg_tx_buf[2] = {((addr & 0x3F) << 1U), data};
    uint8_t reg_rx_buf[2] = 0;

    spi_transaction_t spi_package = {
        .length    = 2 * 8,
        .tx_buffer = reg_tx_buf,
        .rx_buffer = reg_rx_buf,
    };

    ESP_ERROR_CHECK(spi_device_polling_transmit(spi_handle, &spi_package));
    return 0;
}

static int spi_set_bitmask(uint8_t addr, uint8_t mask) {
    uint8_t temp = 0U;
    spi_read_reg(addr, &temp);
    spi_write_reg(addr, temp | mask);
    return 0;
}

static int spi_reset_bitmask(uint8_t addr, uint8_t mask) {
    uint8_t temp = 0U;
    spi_read_reg(addr, &temp);
    spi_write_reg(addr, temp & ~(mask));
    return 0;
}

static int spi_connection_test(void) {
    // Test SPI connetion by reading version number
    uint8_t temp = 0U;
    spi_read_reg(0x37, &temp);

    /* From datasheet:  MFRC522 version 1.0 software version is: 91h.
                        MFRC522 version 2.0 software version is: 92h.
                        */
    if ((temp & 0xF0) != 0x90) return -1;

    return 0;
}

static int rfid_self_test(void) {
    // perform mfrc522 self test
    return -1;
}

static int spi_config(void) {

    spi_bus_config_t bus_config = {
        .mosi_io_num = RFID_PIN_MOSI,
        .miso_io_num = RFID_PIN_MISO,
        .sclk_io_num = RFID_PIN_SCLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = SPI_BUF_SIZE,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(RFID_SPI_HOST, &bus_config, SPI_DMA_CH_AUTO));

    spi_device_interface_config_t dev_cfg = {
        .clock_speed_hz = SPI_CLOCK_HZ,
        .mode           = 0,
        .spics_io_num   = RFID_PIN_CS,
        .queue_size     = 1,
    };
    ESP_ERROR_CHECK(spi_bus_add_device(RFID_SPI_HOST, &dev_cfg, &spi_handle));

    if (spi_connection_test() != 0) {
        return -1;
    }

    return 0;
}

static void spi_deconfig(void) {
    spi_bus_remove_device(spi_handle);
    spi_bus_free(RFID_SPI_HOST);
}

// This function configures the registers to communicate with ISO-14443 Type A devices 
int rfid_reg_config(void) {

    // Reset device
    spi_set_bitmask(0x01, 0x0F);

    // Poll the ready bit
    uint8_t ret_data = 0;
    for (int timeout = 1000; ; --i) {
        if (timeout < 0) return -1;

        vTaskDelay(1);

        if (spi_read_reg(0x01, &ret_data) != 0) return -1;

        if (ret_data & 0x10) {
            break;
        }
    }

    // Register reset values are assumed after this point    

    // Set 100% ASK
    if (spi_write_reg(0x15, 0x40) != 0) return -1;
    
    // Set CRC mode according to ISO 14443-A requirement
    if (spi_write_reg(0x11, 0x3D) != 0) return -1;

    // Antenna on
    if (spi_write_reg(0x14, 0x83) != 0) return -1;
    
    return 0;
}

int rfid_mfrc_error_check(void) {
    uint8_t control_reg, error_reg;
    spi_read_reg(0x0C, &control_reg);
    spi_read_reg(0x06, &error_reg);

    if (control_reg & 0x07) {
        // Invalid bit error
        return -(control_reg & 0x07);
    }

    if (error_reg & 0x13) {
        // Misc error
        return -(error_reg & 0x13);
    }

    return 0;
}

int rfid_trancieve_routine(void){
    return -1;
}

int rfid_send_command_reqa(void) {
    spi_write_reg(0x0D, 0x07);  // Set bit framing reg to read 7 bits
    spi_write_reg(0x09, 0x26);  // Send REQA command into transcieve buffer

    spi_write_reg(0x01, 0x0C);      // Send the command to trancieve
    spi_set_bitmask(0x0D, 0x80);    // Just kidding, now we actually start transcieving

    if (rfid_mfrc_error_check() != 0) {
        return -1;
    }

    uint8_t num_bytes;
    spi_read_reg(0x0A, &num_bytes);

    if (num_bytes != 2) {
        return -1;
    }

    spi_read_multi(0x09, 2U);
    
    if ((rx_buf[1] != 0x04) || (rx_buf[2] != 0x00)) {
        return -1;
    }
    
    return 0;
}

int rfid_send_command_anticollision(uint64_t *uid) {
    if (uid == NULL) return -1;

    spi_write_reg(0x0D, 0x00);  // Indicate last part of transceive is 8 bits

    // Send ANTICOLLISION command into transcieve buffer
    spi_write_reg(0x09, 0x93);  
    spi_write_reg(0x09, 0x20);

    spi_write_reg(0x01, 0x0C);      // Send the command to trancieve
    spi_set_bitmask(0x0D, 0x80);    // Just kidding, now we actually start transcieving

    if (rfid_mfrc_error_check() != 0) {
        return -1;
    }

    uint8_t num_bytes;
    spi_read_reg(0x0A, &num_bytes);

    if (num_bytes != 4) {
        return -1;
    }

    // TODO: Calculate checksum to validate
    // Does this work will all types of RFID cards?

    for (int i = 0; i < 4, ++i) {
        *uid << 8;
        *uid |= rx_buf[i + 1];
    }

    return 0;
}

void rfid_task(void *arg) {
    if (spi_config() != 0) {
        vTaskDelete(NULL);
        return;
    }

    if (rfid_reg_config() != 0) {
        spi_deconfig();
        vTaskDelete(NULL);
        return;
    }

    rfid_input_t *args = (rfid_input_t *)arg;
    if (!args->queue) {
        spi_deconfig();
        vTaskDelete(NULL);
        return;
    }

    for ( ;; ) {
        // poll for new input data

        // if new data = true

        // Extract UUID

        // Extract Name if present

        // Add new data to shared queue

        vTaskDelay(1000);
    }
}

/*
Example spi:
    uint8_t tx_buf[SPI_BUF_SIZE] = {
        0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77,
        0x88, 0x99, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF,
    };
    uint8_t rx_buf[SPI_BUF_SIZE];

    memset(rx_buf, 0, sizeof(rx_buf));

    spi_transaction_t trans = {
        .length    = sizeof(tx_buf) * 8,    // Unit is bits
        .tx_buffer = tx_buf,
        .rx_buffer = rx_buf,
    };

    ESP_ERROR_CHECK(spi_device_polling_transmit(dev_handle, &trans));
*/