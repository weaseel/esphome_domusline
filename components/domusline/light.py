import logging
import subprocess
from pathlib import Path

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome import final_validate as fv, pins
from esphome.components import light, spi
from esphome.const import (
    CONF_CS_PIN,
    CONF_MISO_PIN,
    CONF_NUMBER,
    CONF_OUTPUT_ID,
    CONF_SPI_ID,
)

_LOGGER = logging.getLogger(__name__)

DEPENDENCIES = ["esp32", "spi"]
AUTO_LOAD = []

CONF_READY_PIN = "ready_pin"
CONF_GDO0_PIN = "gdo0_pin"
CONF_RX_ENABLED = "rx_enabled"
CONF_PAYLOAD_ID = "payload_id"

domusline_ns = cg.esphome_ns.namespace("domusline")
DomusLine = domusline_ns.class_(
    "DomusLine", cg.PollingComponent, light.LightOutput, spi.SPIDevice
)

CONFIG_SCHEMA = (
    light.BRIGHTNESS_ONLY_LIGHT_SCHEMA.extend(
        {
            cv.GenerateID(CONF_OUTPUT_ID): cv.declare_id(DomusLine),
            cv.Optional(CONF_READY_PIN): cv.int_range(min=0, max=39),
            cv.Optional(CONF_GDO0_PIN): pins.internal_gpio_input_pin_schema,
            cv.Optional(CONF_RX_ENABLED, default=True): cv.boolean,
            cv.Optional(CONF_PAYLOAD_ID, default=0x7AEF): cv.hex_int_range(
                min=0, max=0xFFFF
            ),
        }
    )
    .extend(cv.COMPONENT_SCHEMA)
    .extend(
        spi.spi_device_schema(
            cs_pin_required=False,
            default_data_rate="250kHz",
            default_mode="mode0",
        )
    )
    .extend(
        {
            cv.Optional(CONF_CS_PIN, default=5): pins.internal_gpio_output_pin_schema,
        }
    )
)

_SPI_FINAL_VALIDATE_SCHEMA = spi.final_validate_device_schema(
    "Domus Line", require_mosi=True, require_miso=True
)


def _final_validate(config):
    _SPI_FINAL_VALIDATE_SCHEMA(config)
    spi_config = fv.get_declaring_config(config[CONF_SPI_ID])
    miso_pin = spi_config[CONF_MISO_PIN][CONF_NUMBER]
    if CONF_READY_PIN in config and config[CONF_READY_PIN] != miso_pin:
        raise cv.Invalid(
            f"ready_pin ({config[CONF_READY_PIN]}) must match SPI miso_pin ({miso_pin})",
            path=[CONF_READY_PIN],
        )
    config[CONF_READY_PIN] = miso_pin
    return config


FINAL_VALIDATE_SCHEMA = _final_validate


def _get_git_revision():
    repo_root = Path(__file__).resolve().parents[2]
    try:
        revision = subprocess.check_output(
            ["git", "-C", str(repo_root), "rev-parse", "--short=12", "HEAD"],
            stderr=subprocess.DEVNULL,
            text=True,
        ).strip()
        has_local_changes = subprocess.check_output(
            ["git", "-C", str(repo_root), "status", "--porcelain"],
            stderr=subprocess.DEVNULL,
            text=True,
        ).strip()
        return f"{revision}-dirty" if has_local_changes else revision
    except (OSError, subprocess.CalledProcessError) as err:
        _LOGGER.warning(
            "Could not determine Domus Line Git revision; boot log will show 'unknown': %s",
            err,
        )
        return "unknown"


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_OUTPUT_ID])
    await cg.register_component(var, config)
    await light.register_light(var, config)
    await spi.register_spi_device(var, config)
    cg.add(var.set_version(_get_git_revision()))
    cg.add(var.set_ready_pin(config[CONF_READY_PIN]))
    cg.add(var.set_rx_enabled(config[CONF_RX_ENABLED]))
    cg.add(var.set_payload_id(config[CONF_PAYLOAD_ID]))
    if CONF_GDO0_PIN in config:
        await cg.add_pin(var.set_gdo0_pin, config[CONF_GDO0_PIN])
