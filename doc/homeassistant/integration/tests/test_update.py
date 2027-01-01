"""Tests of the firmware update entity and its repair issues."""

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
import asyncio
from collections.abc import Iterator
from contextlib import contextmanager
from typing import Any
from unittest.mock import AsyncMock, MagicMock, patch

# Home Assistant and pytest are provided by the test environment only.
# pylint: disable=import-error
import pytest
from homeassistant.components.repairs import RepairsFlow
from homeassistant.components.update import UpdateEntityFeature
from homeassistant.config_entries import ConfigEntry
from homeassistant.core import HomeAssistant
from homeassistant.data_entry_flow import FlowResultType
from homeassistant.exceptions import HomeAssistantError
from homeassistant.helpers import device_registry as dr
from homeassistant.helpers import entity_registry as er
from homeassistant.helpers import issue_registry as ir
from pytest_homeassistant_custom_component.test_util.aiohttp import (
    AiohttpClientMocker,
)

from custom_components.pixelix import repairs
from custom_components.pixelix.api import PixelixAuthError, PixelixClient, PixelixConnectionError
from custom_components.pixelix.catalog import Catalog, FirmwareImages, Release
from custom_components.pixelix.const import (
    CONF_INCLUDE_PRERELEASES,
    DOMAIN,
    RELEASE_URL,
)
from custom_components.pixelix.installer import InstallStage, PixelixInstallError
from custom_components.pixelix.update import PixelixFirmwareUpdate

from .helpers import (
    DEVICE_ID_A,
    HOST_A,
    HOSTNAME_A,
    HW_VERSION,
    MAC_A,
    api_url,
    device_id,
    setup_entry,
)

###############################################################################
# Variables
###############################################################################
IMAGES = FirmwareImages("http://f", "a" * 64, "littlefs.bin", "http://l", "b" * 64)
STABLE = Release("11.0.0", "v11.0.0", False, {HW_VERSION: IMAGES})
RELEASE_CANDIDATE = Release("11.1.0-rc.1", "v11.1.0-rc.1", True, {HW_VERSION: IMAGES})
UPDATER_URL = "http://192.168.1.50"

###############################################################################
# Classes
###############################################################################

###############################################################################
# Functions
###############################################################################


def mock_device(
    aioclient_mock: AiohttpClientMocker,
    sw_version: str,
    hw_version: str = HW_VERSION,
    **kwargs: Any,
) -> None:
    """Mock the /device endpoint with a version and a build target.

    Args:
        aioclient_mock: The HTTP client mock.
        sw_version: The swVersion which the device reports.
        hw_version: The hwVersion which the device reports.
        **kwargs: Arguments of the mocked response, which replace the
            successful answer, e.g. an exception.

    Returns:
        None.
    """
    aioclient_mock.clear_requests()

    if not kwargs:
        kwargs = {
            "json": {
                "status": "ok",
                "data": {
                    "device": {
                        "id": DEVICE_ID_A,
                        "name": HOSTNAME_A,
                        "model": "Pixelix",
                        "manufacturer": "BlueAndi & Friends",
                        "swVersion": sw_version,
                        "hwVersion": hw_version,
                        "mac": MAC_A,
                    }
                },
            }
        }

    aioclient_mock.get(api_url(HOST_A, "/device"), **kwargs)


@contextmanager
def patched_installer(**kwargs: Any) -> Iterator[MagicMock]:
    """Replace the firmware installer of the update platform.

    Args:
        **kwargs: Attributes of the mocked installer instance, e.g. the
            ``async_install`` mock.

    Yields:
        The mocked installer class.
    """
    instance = MagicMock()
    instance.async_install = AsyncMock()
    instance.async_restore_backup = AsyncMock(return_value=True)
    for name, value in kwargs.items():
        setattr(instance, name, value)

    with patch(
        "custom_components.pixelix.update.FirmwareInstaller",
        return_value=instance,
    ) as installer_class:
        yield installer_class


# The arguments are the fixtures and the scenario of the device.
# pylint: disable-next=too-many-arguments,too-many-positional-arguments
async def setup_update(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    catalog_fetch: AsyncMock,
    catalog: Catalog,
    sw_version: str = "v10.0.0",
    hw_version: str = HW_VERSION,
) -> tuple[ConfigEntry, str]:
    """Set up a device which reports a version and a catalog.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The HTTP client mock.
        catalog_fetch: The mock of the catalog download.
        catalog: The catalog of the coordinator.
        sw_version: The swVersion which the device reports.
        hw_version: The hwVersion which the device reports.

    Returns:
        The config entry and the entity id of the update entity.
    """
    catalog_fetch.return_value = catalog
    mock_device(aioclient_mock, sw_version, hw_version)
    entry = await setup_entry(hass)
    entity_id = er.async_get(hass).async_get_entity_id("update", DOMAIN, f"{entry.unique_id}_firmware")
    assert entity_id is not None

    return entry, entity_id


def get_entity(hass: HomeAssistant, entity_id: str) -> PixelixFirmwareUpdate:
    """Get the update entity object.

    Args:
        hass: The Home Assistant test instance.
        entity_id: The entity id of the update entity.

    Returns:
        The entity of the update platform.
    """
    entity = hass.data["entity_components"]["update"].get_entity(entity_id)
    assert isinstance(entity, PixelixFirmwareUpdate)

    return entity


async def call_install(hass: HomeAssistant, entity_id: str) -> None:
    """Call the update.install action.

    Args:
        hass: The Home Assistant test instance.
        entity_id: The entity id of the update entity.

    Returns:
        None.
    """
    await hass.services.async_call("update", "install", {"entity_id": entity_id}, blocking=True)


async def test_entity_offers_update(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    catalog_fetch: AsyncMock,
) -> None:
    """A newer release for the target of the device is offered.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        catalog_fetch: The mock of the catalog download.

    Returns:
        None.
    """
    _, entity_id = await setup_update(hass, aioclient_mock, catalog_fetch, Catalog(STABLE, STABLE))

    state = hass.states.get(entity_id)

    assert state is not None
    assert "on" == state.state
    assert "10.0.0" == state.attributes["installed_version"]
    assert "11.0.0" == state.attributes["latest_version"]
    assert state.attributes["release_url"].endswith("/tag/v11.0.0")
    assert (RELEASE_URL + "v11.0.0") == state.attributes["release_url"]
    assert UpdateEntityFeature.INSTALL | UpdateEntityFeature.PROGRESS == state.attributes["supported_features"]


async def test_prerelease_option(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    catalog_fetch: AsyncMock,
) -> None:
    """A pre-release is offered only if the option is set.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        catalog_fetch: The mock of the catalog download.

    Returns:
        None.
    """
    entry, entity_id = await setup_update(hass, aioclient_mock, catalog_fetch, Catalog(STABLE, RELEASE_CANDIDATE))
    state = hass.states.get(entity_id)

    assert state is not None
    assert "11.0.0" == state.attributes["latest_version"]

    hass.config_entries.async_update_entry(entry, options={CONF_INCLUDE_PRERELEASES: True})
    await hass.async_block_till_done()
    state = hass.states.get(entity_id)

    assert state is not None
    assert "11.1.0-rc.1" == state.attributes["latest_version"]


async def test_unsupported_target_offers_no_update(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    catalog_fetch: AsyncMock,
) -> None:
    """A target without installable images is not offered an update.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        catalog_fetch: The mock of the catalog download.

    Returns:
        None.
    """
    _, entity_id = await setup_update(
        hass,
        aioclient_mock,
        catalog_fetch,
        Catalog(STABLE, STABLE),
        hw_version="ulanzi-tc002-LED-52x16",
    )

    state = hass.states.get(entity_id)

    assert state is not None
    assert "off" == state.state

    aioclient_mock.mock_calls.clear()
    with patched_installer() as installer_class, pytest.raises(HomeAssistantError, match="No firmware images"):
        await get_entity(hass, entity_id).async_install(None, False)

    installer_class.assert_not_called()
    assert aioclient_mock.mock_calls
    assert all(str(url).endswith("/device") for _, url, _, _ in aioclient_mock.mock_calls)


async def test_install_calls_installer_and_clears_issue(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    catalog_fetch: AsyncMock,
) -> None:
    """A successful installation updates the version and removes the issue.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        catalog_fetch: The mock of the catalog download.

    Returns:
        None.
    """
    entry, entity_id = await setup_update(hass, aioclient_mock, catalog_fetch, Catalog(STABLE, STABLE))
    ir.async_create_issue(
        hass,
        DOMAIN,
        f"install_failed_{entry.entry_id}",
        is_fixable=False,
        severity=ir.IssueSeverity.ERROR,
        translation_key="install_failed",
        translation_placeholders={"name": "x", "stage": "flash", "url": "u"},
    )
    mock_device(aioclient_mock, "v11.0.0")

    with patched_installer() as installer_class:
        await call_install(hass, entity_id)

    installer_class.return_value.async_install.assert_awaited_once_with(STABLE, HW_VERSION, DEVICE_ID_A)
    state = hass.states.get(entity_id)
    assert state is not None
    assert "off" == state.state
    assert not state.attributes["in_progress"]
    assert ir.async_get(hass).async_get_issue(DOMAIN, f"install_failed_{entry.entry_id}") is None
    device = dr.async_get(hass).async_get(device_id(hass, entry))
    assert device is not None
    assert "v11.0.0" == device.sw_version


async def test_install_failure_in_updater_creates_issue(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    catalog_fetch: AsyncMock,
) -> None:
    """A failure in the updater leaves an issue with the updater address.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        catalog_fetch: The mock of the catalog download.

    Returns:
        None.
    """
    entry, entity_id = await setup_update(hass, aioclient_mock, catalog_fetch, Catalog(STABLE, STABLE))
    error = PixelixInstallError("boom", InstallStage.FLASH, UPDATER_URL)

    with patched_installer(async_install=AsyncMock(side_effect=error)), pytest.raises(HomeAssistantError):
        await call_install(hass, entity_id)

    issue = ir.async_get(hass).async_get_issue(DOMAIN, f"install_failed_{entry.entry_id}")
    assert issue is not None
    assert not issue.is_fixable
    assert "install_failed" == issue.translation_key
    assert issue.translation_placeholders is not None
    assert "flash" == issue.translation_placeholders["stage"]
    assert UPDATER_URL == issue.translation_placeholders["url"]
    assert entry.title == issue.translation_placeholders["name"]
    state = hass.states.get(entity_id)
    assert state is not None
    assert not state.attributes["in_progress"]
    assert ir.async_get(hass).async_get_issue(DOMAIN, f"restore_pending_{entry.entry_id}") is None


async def test_install_failure_before_switch_creates_no_issue(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    catalog_fetch: AsyncMock,
) -> None:
    """A failure before the switch to the updater creates no issue.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        catalog_fetch: The mock of the catalog download.

    Returns:
        None.
    """
    entry, entity_id = await setup_update(hass, aioclient_mock, catalog_fetch, Catalog(STABLE, STABLE))
    error = PixelixInstallError("no download", InstallStage.PREPARE)

    with patched_installer(async_install=AsyncMock(side_effect=error)), pytest.raises(HomeAssistantError):
        await call_install(hass, entity_id)

    assert ir.async_get(hass).async_get_issue(DOMAIN, f"install_failed_{entry.entry_id}") is None


async def test_install_fails_if_device_is_not_reachable(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    catalog_fetch: AsyncMock,
) -> None:
    """The installer is not started if the device id can not be read.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        catalog_fetch: The mock of the catalog download.

    Returns:
        None.
    """
    _, entity_id = await setup_update(hass, aioclient_mock, catalog_fetch, Catalog(STABLE, STABLE))
    mock_device(aioclient_mock, "v10.0.0", exc=PixelixConnectionError("offline"))

    with patched_installer() as installer_class, pytest.raises(HomeAssistantError):
        await call_install(hass, entity_id)

    installer_class.assert_not_called()


async def test_install_auth_failure_starts_reauth(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    catalog_fetch: AsyncMock,
) -> None:
    """A rejected web login starts the reauthentication.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        catalog_fetch: The mock of the catalog download.

    Returns:
        None.
    """
    entry, entity_id = await setup_update(hass, aioclient_mock, catalog_fetch, Catalog(STABLE, STABLE))

    with patched_installer(async_install=AsyncMock(side_effect=PixelixAuthError("no"))), pytest.raises(HomeAssistantError):
        await call_install(hass, entity_id)

    await hass.async_block_till_done()
    flows = hass.config_entries.flow.async_progress()
    assert [(entry.entry_id, "reauth")] == [(flow["context"]["entry_id"], flow["context"]["source"]) for flow in flows]


async def test_progress_is_reported(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    catalog_fetch: AsyncMock,
) -> None:
    """The progress of the installer is shown while it runs.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        catalog_fetch: The mock of the catalog download.

    Returns:
        None.
    """
    _, entity_id = await setup_update(hass, aioclient_mock, catalog_fetch, Catalog(STABLE, STABLE))
    finish = asyncio.Event()
    started = asyncio.Event()

    with patched_installer() as installer_class:

        async def run(*_args: Any) -> None:
            """Report 30 percent and wait until the test lets it finish.

            Args:
                _args: The release, target and device id.

            Returns:
                None.
            """
            installer_class.call_args.kwargs["progress"](30)
            started.set()
            await finish.wait()

        installer_class.return_value.async_install = AsyncMock(side_effect=run)
        task = hass.async_create_task(call_install(hass, entity_id))
        await started.wait()

        state = hass.states.get(entity_id)
        assert state is not None
        assert state.attributes["in_progress"]
        assert 30 == state.attributes["update_percentage"]

        finish.set()
        await task

    state = hass.states.get(entity_id)
    assert state is not None
    assert not state.attributes["in_progress"]


async def test_restore_failure_creates_fixable_issue(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    catalog_fetch: AsyncMock,
) -> None:
    """A failed restore leaves a fixable issue besides the install issue.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        catalog_fetch: The mock of the catalog download.

    Returns:
        None.
    """
    entry, entity_id = await setup_update(hass, aioclient_mock, catalog_fetch, Catalog(STABLE, STABLE))
    error = PixelixInstallError("x", InstallStage.RESTORE)

    with patched_installer(async_install=AsyncMock(side_effect=error)), pytest.raises(HomeAssistantError):
        await call_install(hass, entity_id)

    registry = ir.async_get(hass)
    install_issue = registry.async_get_issue(DOMAIN, f"install_failed_{entry.entry_id}")
    restore_issue = registry.async_get_issue(DOMAIN, f"restore_pending_{entry.entry_id}")
    assert install_issue is not None
    assert install_issue.translation_placeholders is not None
    assert HOST_A in install_issue.translation_placeholders["url"]
    assert restore_issue is not None
    assert restore_issue.is_fixable
    assert {"entry_id": entry.entry_id} == restore_issue.data
    assert "restore_pending" == restore_issue.translation_key
    assert {"name": entry.title} == restore_issue.translation_placeholders


def create_restore_issues(hass: HomeAssistant, entry: ConfigEntry) -> None:
    """Create the issues which a failed restore leaves.

    Args:
        hass: The Home Assistant test instance.
        entry: The config entry of the device.

    Returns:
        None.
    """
    for key, fixable in (("install_failed", False), ("restore_pending", True)):
        ir.async_create_issue(
            hass,
            DOMAIN,
            f"{key}_{entry.entry_id}",
            is_fixable=fixable,
            severity=ir.IssueSeverity.ERROR,
            translation_key=key,
            translation_placeholders={"name": entry.title, "stage": "restore", "url": "u"},
        )


async def start_restore_flow(hass: HomeAssistant, entry: ConfigEntry) -> RepairsFlow:
    """Create the repair flow of the restore issue.

    Args:
        hass: The Home Assistant test instance.
        entry: The config entry of the device.

    Returns:
        The flow, which is bound to Home Assistant.
    """
    flow = await repairs.async_create_fix_flow(hass, f"restore_pending_{entry.entry_id}", {"entry_id": entry.entry_id})
    flow.hass = hass
    flow.handler = DOMAIN

    return flow


async def test_restore_repair_flow(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    catalog_fetch: AsyncMock,
) -> None:
    """The repair flow restores the backup and removes both issues.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        catalog_fetch: The mock of the catalog download.

    Returns:
        None.
    """
    entry, _ = await setup_update(hass, aioclient_mock, catalog_fetch, Catalog(STABLE, STABLE))
    create_restore_issues(hass, entry)
    flow = await start_restore_flow(hass, entry)

    assert isinstance(flow, RepairsFlow)
    form = await flow.async_step_init()
    assert FlowResultType.FORM == form["type"]
    assert "confirm" == form["step_id"]
    assert {"name": entry.title} == form["description_placeholders"]

    with patched_installer() as installer_class:
        result = await flow.async_step_confirm({})

    installer_class.return_value.async_restore_backup.assert_awaited_once_with()
    assert FlowResultType.CREATE_ENTRY == result["type"]
    registry = ir.async_get(hass)
    assert registry.async_get_issue(DOMAIN, f"install_failed_{entry.entry_id}") is None
    assert registry.async_get_issue(DOMAIN, f"restore_pending_{entry.entry_id}") is None


async def test_restore_repair_flow_aborts_on_failure(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    catalog_fetch: AsyncMock,
) -> None:
    """A failed restore aborts the flow and keeps the issue.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        catalog_fetch: The mock of the catalog download.

    Returns:
        None.
    """
    entry, _ = await setup_update(hass, aioclient_mock, catalog_fetch, Catalog(STABLE, STABLE))
    create_restore_issues(hass, entry)
    flow = await start_restore_flow(hass, entry)

    with patched_installer(async_restore_backup=AsyncMock(side_effect=PixelixConnectionError("offline"))):
        result = await flow.async_step_confirm({})

    assert FlowResultType.ABORT == result["type"]
    assert "restore_failed" == result["reason"]
    assert ir.async_get(hass).async_get_issue(DOMAIN, f"restore_pending_{entry.entry_id}") is not None


async def test_second_install_is_refused(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    catalog_fetch: AsyncMock,
) -> None:
    """A second installation is refused while one runs and the installer is built once.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        catalog_fetch: The mock of the catalog download.

    Returns:
        None.
    """
    _, entity_id = await setup_update(hass, aioclient_mock, catalog_fetch, Catalog(STABLE, STABLE))
    finish = asyncio.Event()
    started = asyncio.Event()

    async def run(*_args: Any) -> None:
        """Block until the test lets the installation finish.

        Args:
            _args: The release, target and device id.

        Returns:
            None.
        """
        started.set()
        await finish.wait()

    with patched_installer(async_install=AsyncMock(side_effect=run)) as installer_class:
        first = hass.async_create_task(call_install(hass, entity_id))
        await started.wait()

        with pytest.raises(HomeAssistantError):
            await call_install(hass, entity_id)
        with pytest.raises(HomeAssistantError, match="Another installation"):
            await get_entity(hass, entity_id).async_install(None, False)

        finish.set()
        await first

    installer_class.assert_called_once()


async def test_entity_claims_device_before_first_await(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    catalog_fetch: AsyncMock,
) -> None:
    """The entity is in progress before it reads the device, so a parallel call is refused.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        catalog_fetch: The mock of the catalog download.

    Returns:
        None.
    """
    _, entity_id = await setup_update(hass, aioclient_mock, catalog_fetch, Catalog(STABLE, STABLE))
    entity = get_entity(hass, entity_id)

    finish = asyncio.Event()

    async def read_device_id() -> str:
        """Answer the device request as soon as the test lets it finish.

        Returns:
            The device id.
        """
        await finish.wait()

        return DEVICE_ID_A

    with (
        patched_installer() as installer_class,
        patch.object(PixelixClient, "async_get_device_id", AsyncMock(side_effect=read_device_id)),
    ):
        first = hass.async_create_task(entity.async_install(None, False))
        await asyncio.sleep(0)
        assert entity.in_progress
        with pytest.raises(HomeAssistantError, match="Another installation"):
            await entity.async_install(None, False)
        finish.set()
        await first

    installer_class.assert_called_once()
    assert not entity.in_progress


async def test_issues_are_persistent(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    catalog_fetch: AsyncMock,
) -> None:
    """The issues of a failed installation survive a restart of Home Assistant.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        catalog_fetch: The mock of the catalog download.

    Returns:
        None.
    """
    entry, entity_id = await setup_update(hass, aioclient_mock, catalog_fetch, Catalog(STABLE, STABLE))
    error = PixelixInstallError("x", InstallStage.RESTORE)

    with patched_installer(async_install=AsyncMock(side_effect=error)), pytest.raises(HomeAssistantError):
        await call_install(hass, entity_id)

    registry = ir.async_get(hass)
    for key in ("install_failed", "restore_pending"):
        issue = registry.async_get_issue(DOMAIN, f"{key}_{entry.entry_id}")
        assert issue is not None
        assert issue.is_persistent


async def test_restore_repair_flow_is_busy(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    catalog_fetch: AsyncMock,
) -> None:
    """The repair flow aborts while an installation or restore runs.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        catalog_fetch: The mock of the catalog download.

    Returns:
        None.
    """
    entry, _ = await setup_update(hass, aioclient_mock, catalog_fetch, Catalog(STABLE, STABLE))
    create_restore_issues(hass, entry)
    flow = await start_restore_flow(hass, entry)

    async with entry.runtime_data.install_lock:
        with patched_installer() as installer_class:
            result = await flow.async_step_confirm({})

    assert FlowResultType.ABORT == result["type"]
    assert "busy" == result["reason"]
    installer_class.assert_not_called()
    assert ir.async_get(hass).async_get_issue(DOMAIN, f"restore_pending_{entry.entry_id}") is not None


async def test_restore_repair_flow_without_backup(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    catalog_fetch: AsyncMock,
) -> None:
    """Without a stored backup the flow aborts and removes the obsolete issues.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        catalog_fetch: The mock of the catalog download.

    Returns:
        None.
    """
    entry, _ = await setup_update(hass, aioclient_mock, catalog_fetch, Catalog(STABLE, STABLE))
    create_restore_issues(hass, entry)
    flow = await start_restore_flow(hass, entry)

    with patched_installer(async_restore_backup=AsyncMock(return_value=False)):
        result = await flow.async_step_confirm({})

    assert FlowResultType.ABORT == result["type"]
    assert "no_backup" == result["reason"]
    registry = ir.async_get(hass)
    assert registry.async_get_issue(DOMAIN, f"install_failed_{entry.entry_id}") is None
    assert registry.async_get_issue(DOMAIN, f"restore_pending_{entry.entry_id}") is None


async def test_restore_repair_flow_without_loaded_entry(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    catalog_fetch: AsyncMock,
) -> None:
    """The flow aborts if the entry is missing or not loaded.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        catalog_fetch: The mock of the catalog download.

    Returns:
        None.
    """
    entry, _ = await setup_update(hass, aioclient_mock, catalog_fetch, Catalog(STABLE, STABLE))
    missing = await repairs.async_create_fix_flow(hass, "restore_pending_x", {"entry_id": "unknown"})
    missing.hass = hass

    assert "restore_failed" == (await missing.async_step_confirm({}))["reason"]

    flow = await start_restore_flow(hass, entry)
    assert await hass.config_entries.async_unload(entry.entry_id)
    await hass.async_block_till_done()
    result = await flow.async_step_confirm({})

    assert FlowResultType.ABORT == result["type"]
    assert "restore_failed" == result["reason"]
