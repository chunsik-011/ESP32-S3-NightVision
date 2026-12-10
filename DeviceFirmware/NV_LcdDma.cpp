#include "NV_LcdDma.h"
#include "NV_Config.h"
#include <SPI.h>
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "esp_attr.h"
#include <string.h>

namespace nv {
namespace {
spi_device_handle_t device = nullptr;
spi_transaction_t pixelTransaction{};
bool pending = false;
void IRAM_ATTR selectDc(spi_transaction_t *transaction) {
  gpio_set_level(static_cast<gpio_num_t>(cfg::kLcdDc),
                 transaction->user ? 1 : 0);
}
esp_err_t sendSmall(bool data, const uint8_t *bytes, size_t count) {
  spi_transaction_t transaction{};
  transaction.length = count * 8;
  transaction.flags = SPI_TRANS_USE_TXDATA;
  transaction.user = data ? reinterpret_cast<void *>(1) : nullptr;
  memcpy(transaction.tx_data, bytes, count);
  return spi_device_polling_transmit(device, &transaction);
}
esp_err_t address(uint8_t command, int start, int end) {
  esp_err_t error = sendSmall(false, &command, 1);
  if (error != ESP_OK) return error;
  const uint8_t bytes[] = {uint8_t(start >> 8), uint8_t(start),
                           uint8_t(end >> 8), uint8_t(end)};
  return sendSmall(true, bytes, sizeof(bytes));
}
}
bool lcdDmaActive() { return device != nullptr; }
esp_err_t beginLcdDma() {
  // Panel initialization is complete. Release Arduino's peripheral before IDF
  // takes ownership; never call Adafruit SPI drawing functions after this.
  SPI.end();
  spi_bus_config_t bus{};
  bus.mosi_io_num = cfg::kLcdMosi;
  bus.miso_io_num = -1;
  bus.sclk_io_num = cfg::kLcdSclk;
  bus.quadwp_io_num = -1;
  bus.quadhd_io_num = -1;
  bus.data4_io_num = bus.data5_io_num = bus.data6_io_num = bus.data7_io_num = -1;
  bus.max_transfer_sz = cfg::kMaxRgb444PixelsPerBlock * sizeof(uint16_t);
  esp_err_t error = spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO);
  if (error != ESP_OK) return error;
  spi_device_interface_config_t config{};
  config.clock_speed_hz = cfg::kGc9a01SpiHz;
  config.mode = 0;
  config.spics_io_num = cfg::kLcdCs;
  config.queue_size = 1;
  config.flags = SPI_DEVICE_HALFDUPLEX;
  config.pre_cb = selectDc;
  error = spi_bus_add_device(SPI2_HOST, &config, &device);
  if (error != ESP_OK) { device = nullptr; spi_bus_free(SPI2_HOST); }
  return error;
}
esp_err_t finishLcdDma() {
  if (!pending) return ESP_OK;
  spi_transaction_t *completed = nullptr;
  const esp_err_t error = spi_device_get_trans_result(device, &completed, portMAX_DELAY);
  if (error != ESP_OK) return error;
  pending = false;
  return completed == &pixelTransaction ? ESP_OK : ESP_FAIL;
}
esp_err_t setLcdDmaRotation(uint8_t rotation) {
  if (!device) return ESP_ERR_INVALID_ARG;
  const esp_err_t drained = finishLcdDma();
  if (drained != ESP_OK) return drained;
  // Match Adafruit_GC9A01A MADCTL values, preserving RGB/BGR order.
  static const uint8_t modes[] = {0x48, 0x28, 0x88, 0xE8};
  const uint8_t command = 0x36;
  const esp_err_t error = sendSmall(false, &command, 1);
  if (error != ESP_OK) return error;
  return sendSmall(true, &modes[rotation & 3], 1);
}
esp_err_t queueLcdDma(int x, int y, int width, int height,
                      const uint16_t *pixels, size_t count) {
  if (!device || !pixels || x < 0 || y < 0 || width <= 0 || height <= 0 ||
      width > 240 || height > 240 || x > 240-width || y > 240-height ||
      count != size_t(width)*height || count > cfg::kMaxRgb444PixelsPerBlock)
    return ESP_ERR_INVALID_ARG;
  // The caller has two internal-RAM buffers. Drain the previous transfer
  // before reusing this descriptor or touching LCD commands/DC.
  esp_err_t error = finishLcdDma();
  if (error != ESP_OK) return error;
  if ((error = address(0x2A, x, x+width-1)) != ESP_OK) return error;
  if ((error = address(0x2B, y, y+height-1)) != ESP_OK) return error;
  const uint8_t writeRam = 0x2C;
  if ((error = sendSmall(false, &writeRam, 1)) != ESP_OK) return error;
  pixelTransaction = {};
  pixelTransaction.length = count * 16;
  pixelTransaction.tx_buffer = pixels;
  pixelTransaction.user = reinterpret_cast<void *>(1);
  error = spi_device_queue_trans(device, &pixelTransaction, portMAX_DELAY);
  pending = error == ESP_OK;
  return error;
}
}  // namespace nv
