"""End-to-end tests of the firmware update of the Pixelix integration.

The update entity and the repair flow run the real installer against the
simulated device, only the address resolution and the polling interval are
replaced.
"""

# MIT License
#
# Copyright (c) 2019 - 2027 Andreas Merkle (web@blue-andi.de)
#
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in
# all copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
# SOFTWARE.

###############################################################################
# Imports
###############################################################################
from collections.abc import Iterator
from typing import Any
from unittest.mock import AsyncMock, patch

# Home Assistant and pytest are provided by the test environment only.
# pylint: disable=import-error
import pytest
from homeassistant.components.repairs import repairs_flow_manager
from homeassistant.const import CONF_HOST, CONF_PASSWORD, CONF_PORT, CONF_SSL, CONF_USERNAME
from homeassistant.core import HomeAssistant
from homeassistant.data_entry_flow import FlowResultType
from homeassistant.exceptions import HomeAssistantError
from homeassistant.helpers import entity_registry as er
from homeassistant.helpers import issue_registry as ir
from homeassistant.helpers.entity_component import async_update_entity
from homeassistant.setup import async_setup_component
from pytest_homeassistant_custom_component.common import MockConfigEntry
from pytest_homeassistant_custom_component.test_util.aiohttp import (
    AiohttpClientMocker,
)

from custom_components.pixelix import install_common, installer
from custom_components.pixelix.catalog import Catalog
from custom_components.pixelix.const import DOMAIN
from custom_components.pixelix.validation import normalize_name

from .fake_device import (
    ENTRY_ID,
    FILESYSTEM_IMAGE,
    FIRMWARE_IMAGE,
    NEW_SW_VERSION,
    OLD_SW_VERSION,
    STORE_KEY,
    FakeDevice,
    make_release,
    mock_catalog_images,
    requested,
    seed_backup,
)
from .fake_tc002 import (
    DATA_IMAGE,
    PROGRAM_IMAGE,
    TC002_DEVICE_ID,
    TC002_HOST,
    FakeTc002Device,
    make_direct_release,
    mock_direct_images,
)
from .helpers import HOST_A, PASSWORD, USERNAME, setup_entry

###############################################################################
# Variables
###############################################################################
CONFIG_FILES = {
    "/configuration/a.json": b"1",
    "/configuration/icon.bmp": b"\x00",
}
INTERRUPTED_ISSUE = f"update_interrupted_{ENTRY_ID}"
UNSUPPORTED_ISSUE = f"updater_unsupported_{ENTRY_ID}"

###############################################################################
# Classes
###############################################################################

###############################################################################
# Functions
###############################################################################


@pytest.fixture(autouse=True)
def fast_polling(monkeypatch: pytest.MonkeyPatch) -> None:
    """Poll the device without waiting between the attempts.

    Args:
        monkeypatch: The pytest monkeypatch fixture.

    Returns:
        None.
    """
    monkeypatch.setattr(install_common, "POLL_INTERVAL", 0)


@pytest.fixture(autouse=True)
def resolver() -> Iterator[AsyncMock]:
    """Resolve the host of the device to its test address.

    Yields:
        The mocked resolver.
    """
    with patch(
        "custom_components.pixelix.installer.async_resolve_ipv4",
        new=AsyncMock(return_value=HOST_A),
    ) as mock:
        yield mock


@pytest.fixture(name="device")
def fixture_device(aioclient_mock: AiohttpClientMocker, catalog_fetch: AsyncMock) -> FakeDevice:
    """Create the simulated device with its configuration and the catalog.

    Args:
        aioclient_mock: The mock of the aiohttp client.
        catalog_fetch: The mock of the catalog download.

    Returns:
        The device, which runs the old version.
    """
    release = make_release()
    catalog_fetch.return_value = Catalog(release, release)
    mock_catalog_images(aioclient_mock, release)
    device = FakeDevice(aioclient_mock)
    device.files = dict(CONFIG_FILES)

    return device


async def setup_device(hass: HomeAssistant) -> str:
    """Set up the config entry of the device and the repairs.

    Args:
        hass: The Home Assistant test instance.

    Returns:
        The entity id of the update entity.
    """
    entry = await setup_entry(hass, entry_id=ENTRY_ID)
    assert await async_setup_component(hass, "repairs", {})
    entity_id = er.async_get(hass).async_get_entity_id("update", DOMAIN, f"{entry.unique_id}_firmware")
    assert entity_id is not None

    return entity_id


async def call_install(hass: HomeAssistant, entity_id: str) -> None:
    """Install the offered update with the update.install action.

    Args:
        hass: The Home Assistant test instance.
        entity_id: The entity id of the update entity.

    Returns:
        None.
    """
    await hass.services.async_call("update", "install", {"entity_id": entity_id}, blocking=True)


async def run_repair(hass: HomeAssistant) -> FlowResultType:
    """Run the repair flow of the interrupted update, as the repairs dashboard does.

    Args:
        hass: The Home Assistant test instance.

    Returns:
        The type of the result after the confirmation.
    """
    manager = repairs_flow_manager(hass)
    assert manager is not None
    form = await manager.async_init(DOMAIN, context={"issue_id": INTERRUPTED_ISSUE})
    assert FlowResultType.FORM == form["type"]
    result = await manager.async_configure(form["flow_id"], {})
    await hass.async_block_till_done()

    return result["type"]


def get_issue(hass: HomeAssistant, issue_id: str) -> ir.IssueEntry | None:
    """Get a repair issue of the integration.

    Args:
        hass: The Home Assistant test instance.
        issue_id: The id of the issue.

    Returns:
        The issue, None if it does not exist.
    """
    return ir.async_get(hass).async_get_issue(DOMAIN, issue_id)


async def test_e2e_install_success(
    hass: HomeAssistant, device: FakeDevice, hass_storage: dict[str, Any]
) -> None:
    """The entity updates the device and keeps its configuration.

    Args:
        hass: The Home Assistant test instance.
        device: The simulated device.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        None.
    """
    entity_id = await setup_device(hass)

    await call_install(hass, entity_id)

    assert device.uploads == [("firmware.bin", FIRMWARE_IMAGE), ("littlefs.bin", FILESYSTEM_IMAGE)]
    assert device.sw_version == NEW_SW_VERSION
    assert device.files == CONFIG_FILES
    assert STORE_KEY not in hass_storage
    assert get_issue(hass, INTERRUPTED_ISSUE) is None
    state = hass.states.get(entity_id)
    assert state is not None
    assert "off" == state.state


async def test_e2e_interrupted_in_updater_recovered_by_repair(
    hass: HomeAssistant, device: FakeDevice, hass_storage: dict[str, Any]
) -> None:
    """A device left in the updater is finished by the repair.

    Args:
        hass: The Home Assistant test instance.
        device: The simulated device.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        None.
    """
    entity_id = await setup_device(hass)
    device.fail_upload_code = "UPLOAD_WRITE_FAILED"

    with pytest.raises(HomeAssistantError):
        await call_install(hass, entity_id)

    assert device.mode == "updater"
    issue = get_issue(hass, INTERRUPTED_ISSUE)
    assert issue is not None
    assert issue.is_fixable
    assert issue.translation_placeholders is not None
    assert f"http://{HOST_A}" == issue.translation_placeholders["url"]

    device.fail_upload_code = None
    assert FlowResultType.CREATE_ENTRY == await run_repair(hass)

    assert device.sw_version == NEW_SW_VERSION
    assert device.mode == "app"
    assert device.files == CONFIG_FILES
    assert STORE_KEY not in hass_storage
    assert get_issue(hass, INTERRUPTED_ISSUE) is None


async def test_e2e_restart_with_pending_backup_creates_issue(
    hass: HomeAssistant, device: FakeDevice, hass_storage: dict[str, Any]
) -> None:
    """A backup of an interrupted update creates the issue at the start and is recovered.

    Args:
        hass: The Home Assistant test instance.
        device: The simulated device.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        None.
    """
    seed_backup(hass_storage, CONFIG_FILES)
    device.mode = "updater"
    device.files = {}

    await setup_device(hass)

    assert get_issue(hass, INTERRUPTED_ISSUE) is not None

    assert FlowResultType.CREATE_ENTRY == await run_repair(hass)

    assert device.sw_version == NEW_SW_VERSION
    assert device.files == CONFIG_FILES
    assert STORE_KEY not in hass_storage
    assert get_issue(hass, INTERRUPTED_ISSUE) is None


async def test_e2e_verify_timeout_then_device_up(
    hass: HomeAssistant,
    device: FakeDevice,
    hass_storage: dict[str, Any],
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    """A device which comes up too late only gets its configuration by the repair.

    Args:
        hass: The Home Assistant test instance.
        device: The simulated device.
        hass_storage: The storage of the Home Assistant test instance.
        monkeypatch: The pytest monkeypatch fixture.

    Returns:
        None.
    """
    monkeypatch.setattr(installer, "APP_TIMEOUT", 0.01)
    entity_id = await setup_device(hass)
    device.boots_after_activate = False

    with pytest.raises(HomeAssistantError):
        await call_install(hass, entity_id)

    assert get_issue(hass, INTERRUPTED_ISSUE) is not None

    device.mode = "app"
    assert FlowResultType.CREATE_ENTRY == await run_repair(hass)

    assert len(device.uploads) == 2
    assert device.sw_version == NEW_SW_VERSION
    assert device.files == CONFIG_FILES
    assert device.restarts == 1
    assert STORE_KEY not in hass_storage
    assert get_issue(hass, INTERRUPTED_ISSUE) is None


async def test_e2e_foreign_updater_after_switch_creates_issue(
    hass: HomeAssistant, device: FakeDevice, hass_storage: dict[str, Any]
) -> None:
    """An updater of another device after the switch gets nothing and leaves the issue.

    Args:
        hass: The Home Assistant test instance.
        device: The simulated device.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        None.
    """
    entity_id = await setup_device(hass)
    device.updater_hostname = "pixelix-BBBBBBBB-99999999"

    with pytest.raises(HomeAssistantError):
        await call_install(hass, entity_id)

    assert not device.uploads
    assert STORE_KEY in hass_storage
    issue = get_issue(hass, INTERRUPTED_ISSUE)
    assert issue is not None
    assert issue.translation_placeholders is not None
    assert {"url": f"http://{HOST_A}", "version": "11.0.0"}.items() <= issue.translation_placeholders.items()


async def test_old_updater_returns_device_and_blocks_offer(
    hass: HomeAssistant,
    device: FakeDevice,
    hass_storage: dict[str, Any],
    aioclient_mock: AiohttpClientMocker,
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    """An updater older than v2.0.0 returns the device to Pixelix and no update is offered.

    Args:
        hass: The Home Assistant test instance.
        device: The simulated device.
        hass_storage: The storage of the Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        monkeypatch: The pytest monkeypatch fixture.

    Returns:
        None.
    """
    monkeypatch.setattr(installer, "UPDATER_TIMEOUT", 0.01)
    entity_id = await setup_device(hass)
    device.legacy_updater = True

    with pytest.raises(HomeAssistantError, match="v2.0.0"):
        await call_install(hass, entity_id)

    assert requested(aioclient_mock, "get", "/activateAppPartition")
    assert not device.uploads
    assert device.mode == "app"
    assert device.sw_version == OLD_SW_VERSION
    assert device.files == CONFIG_FILES
    assert STORE_KEY not in hass_storage
    assert get_issue(hass, INTERRUPTED_ISSUE) is None
    issue = get_issue(hass, UNSUPPORTED_ISSUE)
    assert issue is not None
    assert {"entry_id": ENTRY_ID, "sw_version": OLD_SW_VERSION} == issue.data
    state = hass.states.get(entity_id)
    assert state is not None
    assert "off" == state.state
    assert "10.0.0" == state.attributes["latest_version"]


async def test_e2e_old_updater_repair_replaces_interrupted_issue(
    hass: HomeAssistant,
    device: FakeDevice,
    hass_storage: dict[str, Any],
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    """A repair which meets an updater older than v2.0.0 ends the interrupted update.

    The device got back to Pixelix by hand after an earlier attempt, the
    repair then finds the old updater. The interrupted update is replaced by
    the issue of the too old updater, so the repair is not offered forever.

    Args:
        hass: The Home Assistant test instance.
        device: The simulated device.
        hass_storage: The storage of the Home Assistant test instance.
        monkeypatch: The pytest monkeypatch fixture.

    Returns:
        None.
    """
    monkeypatch.setattr(installer, "UPDATER_TIMEOUT", 0.01)
    seed_backup(hass_storage, CONFIG_FILES)
    device.legacy_updater = True
    entity_id = await setup_device(hass)
    assert get_issue(hass, INTERRUPTED_ISSUE) is not None

    assert FlowResultType.ABORT == await run_repair(hass)

    assert not device.uploads
    assert device.mode == "app"
    assert device.files == CONFIG_FILES
    assert get_issue(hass, INTERRUPTED_ISSUE) is None
    issue = get_issue(hass, UNSUPPORTED_ISSUE)
    assert issue is not None
    assert {"entry_id": ENTRY_ID, "sw_version": OLD_SW_VERSION} == issue.data
    # The entity shows the blocked offer with its next poll.
    await async_update_entity(hass, entity_id)
    state = hass.states.get(entity_id)
    assert state is not None
    assert "off" == state.state


async def setup_tc002(hass: HomeAssistant, aioclient_mock: AiohttpClientMocker, catalog_fetch: AsyncMock) -> tuple[FakeTc002Device, str]:
    """Set up an Ulanzi TC002 with an offered update.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        catalog_fetch: The mock of the catalog download.

    Returns:
        The simulated device and the entity id of its update entity.
    """
    release = make_direct_release()
    catalog_fetch.return_value = Catalog(release, release)
    mock_direct_images(aioclient_mock, release)
    tc002 = FakeTc002Device(aioclient_mock)
    entry = MockConfigEntry(
        domain=DOMAIN,
        entry_id=ENTRY_ID,
        version=2,
        unique_id=normalize_name(TC002_DEVICE_ID),
        title="pixelix-CCCCCCCC",
        data={CONF_HOST: TC002_HOST, CONF_PORT: 443, CONF_SSL: True, CONF_USERNAME: USERNAME, CONF_PASSWORD: PASSWORD},
    )
    entry.add_to_hass(hass)
    assert await hass.config_entries.async_setup(entry.entry_id)
    await hass.async_block_till_done()
    entity_id = er.async_get(hass).async_get_entity_id("update", DOMAIN, f"{entry.unique_id}_firmware")
    assert entity_id is not None

    return tc002, entity_id


async def test_e2e_tc002_rollback_keeps_offer(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker, catalog_fetch: AsyncMock
) -> None:
    """A rolled back firmware fails the installation, keeps the offer and creates no repair issue.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        catalog_fetch: The mock of the catalog download.

    Returns:
        None.
    """
    tc002, entity_id = await setup_tc002(hass, aioclient_mock, catalog_fetch)
    tc002.rollback = True

    with pytest.raises(HomeAssistantError):
        await call_install(hass, entity_id)

    assert tc002.sw_version == OLD_SW_VERSION
    assert not ir.async_get(hass).issues
    state = hass.states.get(entity_id)
    assert state is not None
    assert "on" == state.state
    assert not state.attributes["in_progress"]


async def test_e2e_tc002_install_success(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker, catalog_fetch: AsyncMock
) -> None:
    """The entity updates an Ulanzi TC002 over HTTPS through the REST API.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        catalog_fetch: The mock of the catalog download.

    Returns:
        None.
    """
    release = make_direct_release()
    catalog_fetch.return_value = Catalog(release, release)
    mock_direct_images(aioclient_mock, release)
    tc002 = FakeTc002Device(aioclient_mock)
    entry = MockConfigEntry(
        domain=DOMAIN,
        entry_id=ENTRY_ID,
        version=2,
        unique_id=normalize_name(TC002_DEVICE_ID),
        title="pixelix-CCCCCCCC",
        data={CONF_HOST: TC002_HOST, CONF_PORT: 443, CONF_SSL: True, CONF_USERNAME: USERNAME, CONF_PASSWORD: PASSWORD},
    )
    entry.add_to_hass(hass)
    assert await hass.config_entries.async_setup(entry.entry_id)
    await hass.async_block_till_done()
    entity_id = er.async_get(hass).async_get_entity_id("update", DOMAIN, f"{entry.unique_id}_firmware")
    assert entity_id is not None
    state = hass.states.get(entity_id)
    assert state is not None
    assert "on" == state.state

    await call_install(hass, entity_id)

    assert tc002.uploads == [("filesystem", DATA_IMAGE), ("firmware", PROGRAM_IMAGE)]
    assert tc002.sw_version == NEW_SW_VERSION
    assert get_issue(hass, INTERRUPTED_ISSUE) is None
    state = hass.states.get(entity_id)
    assert state is not None
    assert "off" == state.state
    assert not state.attributes["in_progress"]
