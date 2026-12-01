#include "domusline.h"
#include "driver/gpio.h"


constexpr uint8_t CC2500_MAX_RX_PACKET_LENGTH = 61;
constexpr uint8_t DOMUSLINE_RF_PAYLOAD_LENGTH = 14;
constexpr uint8_t CC2500_GDO0_SYNC_WORD = 0x06;
constexpr uint8_t CC2500_GDO0_PACKET_CRC_OK = 0x07;
constexpr uint8_t CC2500_GDO0_HIGH_IMPEDANCE = 0x2E;
constexpr uint32_t CC2500_READY_TIMEOUT_US = 10000;
constexpr uint8_t CC2500_MCSM1_IDLE_AFTER_RX = 0x30;
constexpr uint8_t CC2500_MCSM1_RX_AFTER_RX = 0x3C;
constexpr uint8_t DOMUSLINE_TX_PACKET_LENGTH = 0x0E;
constexpr uint8_t DOMUSLINE_TX_PAYLOAD_OFFSET = 2;
constexpr uint8_t DOMUSLINE_TX_CHECKSUM_OFFSET = 13;
constexpr uint8_t DOMUSLINE_PAYLOAD_LENGTH = 11;
constexpr uint8_t DOMUSLINE_RX_CHECKSUM_OFFSET = 12;
constexpr uint8_t DOMUSLINE_RX_TERMINATOR_OFFSET = 13;
constexpr uint8_t DOMUSLINE_RX_PAYLOAD_OFFSET = 1;
constexpr uint8_t DOMUSLINE_RX_SYNC_OFFSET = 0;
constexpr uint8_t DOMUSLINE_RX_PAYLOAD_MARKER_OFFSET = 1;
constexpr uint8_t DOMUSLINE_RX_PAYLOAD_ID_HIGH_OFFSET = 2;
constexpr uint8_t DOMUSLINE_RX_PAYLOAD_ID_LOW_OFFSET = 3;
constexpr uint8_t DOMUSLINE_OPCODE_OFFSET = 4;
constexpr uint8_t DOMUSLINE_ARGUMENT_OFFSET = 5;
constexpr uint8_t DOMUSLINE_RF_PADDING_BYTE = 0x00;
constexpr uint8_t DOMUSLINE_RF_TRAILER = 0xFF;
constexpr uint8_t DOMUSLINE_RF_PACKET_SYNC = 0x68;
constexpr uint8_t DOMUSLINE_RF_PAYLOAD_MARKER = 0x05;
constexpr uint8_t DOMUSLINE_RF_TERMINATOR = 0x16;

namespace esphome {
namespace domusline {

namespace {
// Theese numbers need a review!!!
constexpr uint8_t DOMUSLINE_NO_ARGUMENT = 0;
constexpr uint8_t DOMUSLINE_ON_OFF_REPEAT_COUNT = 6;
constexpr uint16_t DOMUSLINE_ON_OFF_REPEAT_DELAY_MS = 35;
constexpr uint8_t DOMUSLINE_BRIGHTNESS_UP_REPEAT_COUNT = 6;
constexpr uint8_t DOMUSLINE_BRIGHTNESS_DOWN_REPEAT_COUNT = 5;
constexpr uint16_t DOMUSLINE_BRIGHTNESS_REPEAT_DELAY_MS = 2;
constexpr uint8_t DOMUSLINE_COLOR_TEMPERATURE_REPEAT_COUNT = 5;
constexpr uint16_t DOMUSLINE_COLOR_TEMPERATURE_REPEAT_DELAY_MS = 2;
}

DomusLine::DomusLine() : PollingComponent(200) {}

    void DomusLine::set_ready_pin(uint8_t pin) { ready_pin_ = pin; }
    void DomusLine::set_gdo0_pin(GPIOPin *pin) { gdo0_pin_ = pin; }
    void DomusLine::set_rx_enabled(bool enabled) { rx_enabled_ = enabled; }
    void DomusLine::set_payload_id(uint16_t payload_id)
    {
        payload_id_high_ = static_cast<uint8_t>((payload_id >> 8) & 0xFF);
        payload_id_low_ = static_cast<uint8_t>(payload_id & 0xFF);
    }
    void DomusLine::set_version(const char *version) { version_ = version; }

    void IRAM_ATTR DomusLine::gdo0_interrupt(DomusLine *arg)
    {
        portENTER_CRITICAL_ISR(&arg->receive_mux_);
        arg->receive_interrupt_pending_ = true;
        portEXIT_CRITICAL_ISR(&arg->receive_mux_);
    }

    uint8_t DomusLine::gdo0_signal_config() const
    {
        if (!rx_enabled_)
            return CC2500_GDO0_HIGH_IMPEDANCE;
        return gdo0_pin_ != nullptr ? CC2500_GDO0_PACKET_CRC_OK : CC2500_GDO0_SYNC_WORD;
    }

    void DomusLine::send_test_command(int opcode, int argument, int repetitions)
    {
        if (opcode < 0 || opcode > 255 || argument < 0 || argument > 255 || repetitions < 1 || repetitions > 6)
        {
            ESP_LOGW("domusline", "Test command rejected: opcode/argument must be 0..255 and repetitions 1..6");
            return;
        }

        ESP_LOGW("domusline", "Sending test command opcode=0x%02X argument=0x%02X repetitions=%d",
                 opcode, argument, repetitions);
        send_domusline_command_raw_repeatedly(static_cast<uint8_t>(opcode), static_cast<uint8_t>(argument),
                                              static_cast<uint8_t>(repetitions), 2);
    }

    void DomusLine::setup() 
    {        
        ESP_LOGI("domusline", "Domus Line component revision: %s", version_);
        ESP_LOGI("domusline", "RX: %s", rx_enabled_ ? "enabled" : "disabled");
        this->spi_setup();
        delay(10);
        this->enable();
        delay(500);
        this->disable();
        
        ESP_LOGD("domusline", "Initializing CC2500");
        initialize_cc2500();
        if (radio_io_failed_)
            return;

        if (rx_enabled_ && gdo0_pin_ != nullptr)
        {
            this->gdo0_pin_->setup();
            if (this->gdo0_pin_->is_internal())
            {
                static_cast<InternalGPIOPin *>(this->gdo0_pin_)
                    ->attach_interrupt(&DomusLine::gdo0_interrupt, this, gpio::INTERRUPT_RISING_EDGE);
                receive_interrupt_pending_ = this->gdo0_pin_->digital_read();
            }
        }
    }

    void DomusLine::update()
    {
        if(lightIsOn && writeCallbackIsRunning == false)
        {
            // This function will be used to increase or decrease the brightness
            // Only called if the light is on!
            if(actualBrightness > setBrightness)
            {
                decrease_light_brightness();
                actualBrightness--;
                ESP_LOGD("domusline", "Decrease brightness to %d", actualBrightness);
            }
            else if(actualBrightness < setBrightness)
            {
                increase_light_brightness();
                actualBrightness++;
                ESP_LOGD("domusline", "Increase brightness to %d", actualBrightness);
            }
        }
    }

    void DomusLine::loop()
    {
        if (!rx_enabled_ || radio_io_failed_)
            return;

        const uint32_t now = millis();
        portENTER_CRITICAL(&receive_mux_);
        const bool interrupt_pending = receive_interrupt_pending_;
        receive_interrupt_pending_ = false;
        portEXIT_CRITICAL(&receive_mux_);

        const uint32_t poll_interval_ms = gdo0_pin_ != nullptr ? 1000 : 5;
        if (!interrupt_pending && now - last_receive_poll_ms < poll_interval_ms)
            return;

        last_receive_poll_ms = now;
        poll_cc2500_rx_fifo();
    }
  
    light::LightTraits DomusLine::get_traits()
    {
        // return the traits this light supports
        auto traits = light::LightTraits();
        traits.set_supported_color_modes({light::ColorMode::ON_OFF, light::ColorMode::COLD_WARM_WHITE});
        traits.set_min_mireds(175);
        traits.set_max_mireds(333);
        return traits;
    }

    void DomusLine::setup_state(light::LightState *state) 
    {
        light_state_ = state;
    }

    void DomusLine::get_current_values(light::LightState *state, uint8_t &currentTemperature, uint8_t &currentBrightness)
    {
        float cold_white, warm_white, brightness;
        // use any of the provided current_values methods
        state->current_values_as_cwww(&cold_white, &warm_white, false);
        state->current_values_as_brightness(&brightness);
        
        currentTemperature = (uint8_t)((255.0*cold_white)/(cold_white + warm_white));
        currentBrightness = (uint8_t)(brightness*10.0 + 0.5);
    }

    void DomusLine::write_state(light::LightState *state)
    {
        writeCallbackIsRunning = true;
        // This will be called by the light to get a new state to be written.
        uint8_t currentTemperature, currentBrightness;
        
        get_current_values(state, currentTemperature, currentBrightness);

        bool currentStatus;
        state->current_values_as_binary(&currentStatus);
        ESP_LOGD("domusline", "Light: %d", currentStatus);
        if(lightIsOn != currentStatus)
        {
            if(currentStatus)
            {
                turn_light_on(currentTemperature);
                lastTemperature = currentTemperature;   // We set the temperature here already
                ESP_LOGD("domusline", "Light on");
            }
            else
            {
                turn_light_off();
                ESP_LOGD("domusline", "Light off");
            }
            lightIsOn = currentStatus;
        }

        if(lightIsOn)
        {
            if(currentTemperature != lastTemperature)
            {
                lastTemperature = currentTemperature;
                
                ESP_LOGD("domusline", "Set temperature to %d", currentTemperature);
                set_light_color_temperature(currentTemperature);
            }
            else
            {
                ESP_LOGD("domusline", "Dont change temperature - old: %d new: %d", lastTemperature, currentTemperature);
            }
        }


        setBrightness = currentBrightness;
        ESP_LOGD("domusline", "setBrightness: %d", setBrightness);
        
        writeCallbackIsRunning = false;
    }

    void DomusLine::transfer_cc2500_bytes(const uint8_t *data, uint8_t length)
    {
        if (radio_io_failed_)
            return;

        this->enable();
        delayMicroseconds(5);
        if (!wait_for_cc2500_ready())
        {
            this->disable();
            return;
        }

        this->write_array(data, length);
        delayMicroseconds(5);
        
        this->disable();
        delayMicroseconds(40);
    }

    bool DomusLine::wait_for_cc2500_ready()
    {
        const uint32_t start = micros();
        while (gpio_get_level(static_cast<gpio_num_t>(this->ready_pin_)) != 0)
        {
            if (micros() - start >= CC2500_READY_TIMEOUT_US)
            {
                radio_io_failed_ = true;
                ESP_LOGE("domusline", "CC2500 MISO did not become ready within %u us; stopping radio I/O",
                         CC2500_READY_TIMEOUT_US);
                this->mark_failed(LOG_STR("CC2500 MISO ready timeout"));
                return false;
            }
            delayMicroseconds(2);
        }
        return true;
    }
    
    void DomusLine::send_cc2500_strobe(Cc2500Strobe strobe)
    {
        const uint8_t value = static_cast<uint8_t>(strobe);
        transfer_cc2500_bytes(&value, 1);
    }

    void DomusLine::write_cc2500_register(Cc2500Register reg, uint8_t value)
    {
        const uint8_t transaction[] = {static_cast<uint8_t>(reg), value};
        transfer_cc2500_bytes(transaction, sizeof(transaction));
    }

    uint8_t DomusLine::read_cc2500_register(Cc2500Register reg)
    {
        if (radio_io_failed_)
            return 0xFF;

        this->enable();
        delayMicroseconds(5);
        if (!wait_for_cc2500_ready())
        {
            this->disable();
            return 0xFF;
        }

        this->transfer_byte(static_cast<uint8_t>(reg) | 0x80);
        const uint8_t value = this->transfer_byte(0xFF);
        delayMicroseconds(5);
        this->disable();
        delayMicroseconds(40);
        return value;
    }

    uint8_t DomusLine::read_cc2500_status_register(Cc2500StatusRegister reg)
    {
        if (radio_io_failed_)
            return 0xFF;

        this->enable();
        delayMicroseconds(5);
        if (!wait_for_cc2500_ready())
        {
            this->disable();
            return 0xFF;
        }

        this->transfer_byte(static_cast<uint8_t>(reg) | 0xC0);
        const uint8_t value = this->transfer_byte(0xFF);
        delayMicroseconds(5);
        this->disable();
        delayMicroseconds(40);
        return value;
    }

    void DomusLine::read_cc2500_rx_fifo(uint8_t *data, uint8_t length)
    {
        if (radio_io_failed_)
            return;

        this->enable();
        delayMicroseconds(5);
        if (!wait_for_cc2500_ready())
        {
            this->disable();
            return;
        }

        this->transfer_byte(static_cast<uint8_t>(Cc2500Register::TX_FIFO) | 0xC0);
        for (uint8_t i = 0; i < length; i++)
            data[i] = this->transfer_byte(0xFF);

        delayMicroseconds(5);
        this->disable();
        delayMicroseconds(40);
    }

    void DomusLine::write_cc2500_burst(Cc2500Register address, const uint8_t *data, uint8_t length)
    {
        if (length > 16)
        {
            ESP_LOGE("domusline", "CC2500 burst write too long: %u", length);
            return;
        }

        uint8_t transaction[17];
        transaction[0] = static_cast<uint8_t>(address) | 0x40;
        for (uint8_t i = 0; i < length; i++)
            transaction[i + 1] = data[i];
        transfer_cc2500_bytes(transaction, length + 1);
    }

    void DomusLine::poll_cc2500_rx_fifo()
    {
        if (radio_io_failed_)
            return;

        while (true)
        {
            const uint8_t rx_bytes = read_cc2500_status_register(Cc2500StatusRegister::RXBYTES);
            if (rx_bytes & 0x80)
            {
                ESP_LOGW("domusline", "CC2500 RX FIFO overflow; flushing receive data");
                flush_cc2500_rx_fifo();
                return;
            }

            uint8_t available = rx_bytes & 0x7F;
            if (pending_rx_packet_length == 0)
            {
                if (available == 0)
                    return;

                read_cc2500_rx_fifo(&pending_rx_packet_length, 1);
                available--;
                if (pending_rx_packet_length == 0 || pending_rx_packet_length > CC2500_MAX_RX_PACKET_LENGTH)
                {
                    ESP_LOGW("domusline", "Invalid CC2500 RX packet length: %u", pending_rx_packet_length);
                    flush_cc2500_rx_fifo();
                    return;
                }
            }

            const uint8_t bytes_needed = pending_rx_packet_length + 2;
            if (available < bytes_needed)
                return;

            uint8_t packet_and_status[CC2500_MAX_RX_PACKET_LENGTH + 2];
            const uint8_t packet_length = pending_rx_packet_length;
            read_cc2500_rx_fifo(packet_and_status, bytes_needed);
            pending_rx_packet_length = 0;

            const bool crc_valid = (packet_and_status[packet_length + 1] & 0x80) != 0;
            process_received_packet(packet_and_status, packet_length, crc_valid);
        }
    }

    void DomusLine::process_received_packet(const uint8_t *packet, uint8_t length, bool crc_valid)
    {
        if (!crc_valid)
        {
            ESP_LOGW("domusline", "Received CC2500 packet with invalid radio CRC");
            return;
        }

        if (length != DOMUSLINE_RF_PAYLOAD_LENGTH ||
            packet[DOMUSLINE_RX_SYNC_OFFSET] != DOMUSLINE_RF_PACKET_SYNC ||
            packet[DOMUSLINE_RX_PAYLOAD_MARKER_OFFSET] != DOMUSLINE_RF_PAYLOAD_MARKER ||
            packet[DOMUSLINE_RX_PAYLOAD_ID_HIGH_OFFSET] != payload_id_high_ ||
            packet[DOMUSLINE_RX_PAYLOAD_ID_LOW_OFFSET] != payload_id_low_ ||
            packet[DOMUSLINE_RX_TERMINATOR_OFFSET] != DOMUSLINE_RF_TERMINATOR)
            return;

        const uint8_t checksum =
            calculate_domusline_xor_checksum(&packet[DOMUSLINE_RX_PAYLOAD_OFFSET], DOMUSLINE_PAYLOAD_LENGTH);
        if (packet[DOMUSLINE_RX_CHECKSUM_OFFSET] != checksum)
        {
            ESP_LOGW("domusline", "Received Domus Line frame with invalid XOR checksum");
            return;
        }

        const uint8_t opcode = packet[DOMUSLINE_OPCODE_OFFSET];
        const uint8_t argument = packet[DOMUSLINE_ARGUMENT_OFFSET];
        const char *command_name = "unknown";
        switch (static_cast<DomusLineCommand>(opcode))
        {
            case DomusLineCommand::LIGHT_ON:
                command_name = "light on";
                break;
            case DomusLineCommand::LIGHT_OFF:
                command_name = "light off";
                break;
            case DomusLineCommand::BRIGHTNESS_UP:
                command_name = "brightness up";
                break;
            case DomusLineCommand::BRIGHTNESS_DOWN:
                command_name = "brightness down";
                break;
            case DomusLineCommand::SET_COLOR_TEMPERATURE:
                command_name = "set color temperature";
                break;
        }

        ESP_LOGI("domusline", "Received Domus Line RF command: %s (opcode 0x%02X, argument 0x%02X)",
                 command_name, opcode, argument);
        synchronize_remote_command(static_cast<DomusLineCommand>(opcode), argument);
    }

    void DomusLine::synchronize_remote_command(DomusLineCommand command, uint8_t argument)
    {
        if (light_state_ == nullptr)
            return;

        auto values = light_state_->remote_values;
        const auto traits = light_state_->get_traits();
        const float min_mireds = traits.get_min_mireds();
        const float max_mireds = traits.get_max_mireds();
        const float color_temperature =
            max_mireds - (static_cast<float>(argument) / 255.0f) * (max_mireds - min_mireds);
        switch (command)
        {
            case DomusLineCommand::LIGHT_ON:
                values.set_color_mode(light::ColorMode::COLD_WARM_WHITE);
                values.set_color_temperature(color_temperature);
                values.set_cold_white(argument / 255.0f);
                values.set_warm_white((255 - argument) / 255.0f);
                values.set_state(true);
                lightIsOn = true;
                lastTemperature = argument;
                break;
            case DomusLineCommand::LIGHT_OFF:
                values.set_state(false);
                lightIsOn = false;
                break;
            case DomusLineCommand::SET_COLOR_TEMPERATURE:
                values.set_color_mode(light::ColorMode::COLD_WARM_WHITE);
                values.set_color_temperature(color_temperature);
                values.set_cold_white(argument / 255.0f);
                values.set_warm_white((255 - argument) / 255.0f);
                lastTemperature = argument;
                break;
            case DomusLineCommand::BRIGHTNESS_UP: // Nothing yet here
            case DomusLineCommand::BRIGHTNESS_DOWN: // Nothing yet here
                return;
        }

        if (!light_state_->set_external_state(values))
            ESP_LOGW("domusline", "Could not synchronize remote command while the light is transitioning");
    }

    void DomusLine::flush_cc2500_rx_fifo()
    {
        pending_rx_packet_length = 0;
        send_cc2500_strobe(Cc2500Strobe::SIDLE);
        send_cc2500_strobe(Cc2500Strobe::SFRX);
        set_cc2500_idle_or_receive_mode();
    }

    void DomusLine::initialize_cc2500()
    {
        send_cc2500_strobe(Cc2500Strobe::SIDLE);
        if (radio_io_failed_)
            return;

        this->enable();
        delayMicroseconds(10);
        this->disable();
        delayMicroseconds(300);

        send_cc2500_strobe(Cc2500Strobe::SRES);
        if (radio_io_failed_)
            return;

        delayMicroseconds(300);

        write_cc2500_register(Cc2500Register::IOCFG0, gdo0_signal_config());
        write_cc2500_register(Cc2500Register::FIFOTHR, 0x07);
        write_cc2500_register(Cc2500Register::SYNC1, 0xD3);
        write_cc2500_register(Cc2500Register::SYNC0, 0x91);
        write_cc2500_register(Cc2500Register::FSCTRL1, 0x09);
        write_cc2500_register(Cc2500Register::FSCTRL0, 0x00);
        write_cc2500_register(Cc2500Register::FREQ2, 0x5D);
        write_cc2500_register(Cc2500Register::FREQ1, 0x93);
        write_cc2500_register(Cc2500Register::FREQ0, 0xB1);
        write_cc2500_register(Cc2500Register::MDMCFG4, 0x2D);
        write_cc2500_register(Cc2500Register::MDMCFG3, 0x3B);
        write_cc2500_register(Cc2500Register::MDMCFG2, 0x73);
        write_cc2500_register(Cc2500Register::MDMCFG1, 0xA2);
        write_cc2500_register(Cc2500Register::MDMCFG0, 0xF8);
        write_cc2500_register(Cc2500Register::CHANNR, 0x10);
        write_cc2500_register(Cc2500Register::DEVIATN, 0x01);
        write_cc2500_register(Cc2500Register::FREND1, 0xB6);
        write_cc2500_register(Cc2500Register::FREND0, 0x10);
        write_cc2500_register(Cc2500Register::MCSM2, 0x07);
        write_cc2500_register(Cc2500Register::MCSM1,
                              rx_enabled_ ? CC2500_MCSM1_RX_AFTER_RX : CC2500_MCSM1_IDLE_AFTER_RX);
        write_cc2500_register(Cc2500Register::MCSM0, 0x18);
        write_cc2500_register(Cc2500Register::FOCCFG, 0x1D);
        write_cc2500_register(Cc2500Register::BSCFG, 0x1C);
        write_cc2500_register(Cc2500Register::AGCCTRL2, 0xC7);
        write_cc2500_register(Cc2500Register::AGCCTRL1, 0x00);
        write_cc2500_register(Cc2500Register::AGCCTRL0, 0xB2);
        write_cc2500_register(Cc2500Register::FSCAL3, 0xEA);
        write_cc2500_register(Cc2500Register::FSCAL2, 0x0A);
        write_cc2500_register(Cc2500Register::FSCAL1, 0x00);
        write_cc2500_register(Cc2500Register::FSCAL0, 0x11);
        write_cc2500_register(Cc2500Register::RCCTRL1, 0x41);
        write_cc2500_register(Cc2500Register::RCCTRL0, 0x00);
        write_cc2500_register(Cc2500Register::WOREVT1, 0x87);
        write_cc2500_register(Cc2500Register::WOREVT0, 0x6B);
        write_cc2500_register(Cc2500Register::WORCTRL, 0xF8);
        write_cc2500_register(Cc2500Register::FSTEST, 0x59);
        write_cc2500_register(Cc2500Register::TEST2, 0x88);
        write_cc2500_register(Cc2500Register::TEST1, 0x31);
        write_cc2500_register(Cc2500Register::TEST0, 0x0B);
        write_cc2500_register(Cc2500Register::IOCFG2, 0x29);
        write_cc2500_register(Cc2500Register::IOCFG0, gdo0_signal_config());
        write_cc2500_register(Cc2500Register::PKTCTRL1, 0x0C);
        write_cc2500_register(Cc2500Register::PKTCTRL0, 0x05);
        write_cc2500_register(Cc2500Register::ADDR, 0x01);
        write_cc2500_register(Cc2500Register::PKTLEN, CC2500_MAX_RX_PACKET_LENGTH);

        (void) read_cc2500_register(Cc2500Register::MDMCFG1);

        const uint8_t pa_table[] = {0xFF, 0xFE, 0xBB, 0xA9, 0x7F, 0x6E, 0x97, 0xC5};
        write_cc2500_burst(Cc2500Register::PATABLE, pa_table, sizeof(pa_table));

        if (radio_io_failed_)
            return;

        send_cc2500_strobe(Cc2500Strobe::SCAL);
        if (radio_io_failed_)
            return;

        delay(3);
        if (rx_enabled_)
        {
            send_cc2500_strobe(Cc2500Strobe::SRX);
            if (radio_io_failed_)
                return;
        }

        delay(2);

        for (uint8_t attempt = 0; attempt < 5; attempt++)
        {
            send_cc2500_strobe(Cc2500Strobe::SIDLE);
            if (radio_io_failed_)
                return;

            send_cc2500_strobe(Cc2500Strobe::SFTX);
            if (radio_io_failed_)
                return;

            send_domusline_command(DomusLineCommand::SET_COLOR_TEMPERATURE, 0x2C);
            if (radio_io_failed_)
                return;

            send_cc2500_strobe(Cc2500Strobe::STX);
            if (radio_io_failed_)
                return;

            delay(3);
        }
        set_cc2500_idle_or_receive_mode();
    }

    void DomusLine::send_domusline_command(DomusLineCommand command, uint8_t argument)
    {
        send_domusline_command_raw(static_cast<uint8_t>(command), argument);
    }

    void DomusLine::send_domusline_command_raw(uint8_t opcode, uint8_t argument)
    {
        if (radio_io_failed_)
            return;

        uint8_t fifo_packet[] = {DOMUSLINE_TX_PACKET_LENGTH, DOMUSLINE_RF_PACKET_SYNC,
                                 DOMUSLINE_RF_PAYLOAD_MARKER, payload_id_high_,
                                 payload_id_low_, opcode, argument,
                                 DOMUSLINE_RF_PADDING_BYTE, DOMUSLINE_RF_PADDING_BYTE,
                                 DOMUSLINE_RF_PADDING_BYTE, DOMUSLINE_RF_PADDING_BYTE,
                                 DOMUSLINE_RF_PADDING_BYTE, DOMUSLINE_RF_PADDING_BYTE,
                                 DOMUSLINE_RF_PADDING_BYTE, DOMUSLINE_RF_TERMINATOR,
                                 DOMUSLINE_RF_TRAILER};
        fifo_packet[DOMUSLINE_TX_CHECKSUM_OFFSET] =
            calculate_domusline_xor_checksum(&fifo_packet[DOMUSLINE_TX_PAYLOAD_OFFSET],
                                             DOMUSLINE_PAYLOAD_LENGTH);

        ESP_LOGD("domusline", "Queue Domus Line command 0x%02X, argument 0x%02X",
                 opcode, argument);
        write_cc2500_burst(Cc2500Register::TX_FIFO, fifo_packet, sizeof(fifo_packet));
    }

    void DomusLine::send_domusline_command_repeatedly(DomusLineCommand command, uint8_t argument,
                                                      uint8_t repeat_count, uint16_t repeat_delay_ms)
    {
        send_domusline_command_raw_repeatedly(static_cast<uint8_t>(command), argument, repeat_count, repeat_delay_ms);
    }

    void DomusLine::send_domusline_command_raw_repeatedly(uint8_t opcode, uint8_t argument,
                                                         uint8_t repeat_count, uint16_t repeat_delay_ms)
    {
        for (uint8_t attempt = 0; attempt < repeat_count; attempt++)
        {
            send_cc2500_strobe(Cc2500Strobe::SIDLE);
            send_cc2500_strobe(Cc2500Strobe::SFTX);
            send_domusline_command_raw(opcode, argument);
            send_cc2500_strobe(Cc2500Strobe::STX);
            delay(repeat_delay_ms);
        }
        set_cc2500_idle_or_receive_mode();
    }

    void DomusLine::turn_light_on(uint8_t currentTemperature)
    {
        send_domusline_command_repeatedly(DomusLineCommand::LIGHT_ON, currentTemperature,
                                          DOMUSLINE_ON_OFF_REPEAT_COUNT, DOMUSLINE_ON_OFF_REPEAT_DELAY_MS);
    }

    void DomusLine::turn_light_off()
    {
        send_domusline_command_repeatedly(DomusLineCommand::LIGHT_OFF, DOMUSLINE_NO_ARGUMENT,
                                          DOMUSLINE_ON_OFF_REPEAT_COUNT, DOMUSLINE_ON_OFF_REPEAT_DELAY_MS);
    }

    void DomusLine::increase_light_brightness()
    {
        send_domusline_command_repeatedly(DomusLineCommand::BRIGHTNESS_UP, DOMUSLINE_NO_ARGUMENT,
                                          DOMUSLINE_BRIGHTNESS_UP_REPEAT_COUNT,
                                          DOMUSLINE_BRIGHTNESS_REPEAT_DELAY_MS);
    }

    void DomusLine::decrease_light_brightness()
    {
        send_domusline_command_repeatedly(DomusLineCommand::BRIGHTNESS_DOWN, DOMUSLINE_NO_ARGUMENT,
                                          DOMUSLINE_BRIGHTNESS_DOWN_REPEAT_COUNT,
                                          DOMUSLINE_BRIGHTNESS_REPEAT_DELAY_MS);
    }

    void DomusLine::set_light_color_temperature(uint8_t currentTemperature)
    {
        send_domusline_command_repeatedly(DomusLineCommand::SET_COLOR_TEMPERATURE, currentTemperature,
                                          DOMUSLINE_COLOR_TEMPERATURE_REPEAT_COUNT,
                                          DOMUSLINE_COLOR_TEMPERATURE_REPEAT_DELAY_MS);
    }

    void DomusLine::set_cc2500_idle_or_receive_mode()
    {
        send_cc2500_strobe(Cc2500Strobe::SIDLE);
        if (rx_enabled_)
            send_cc2500_strobe(Cc2500Strobe::SRX);
    }

    uint8_t DomusLine::calculate_domusline_xor_checksum(const uint8_t *data, std::size_t length)
    {
        uint8_t checksum = 0;
        for (std::size_t i = 0; i < length; i++)
            checksum ^= data[i];
        return checksum;
    }


}
}