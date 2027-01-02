"""Config flow of the Pixelix integration."""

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
from typing import Any
from collections.abc import Mapping

# Home Assistant and voluptuous are provided by the HA runtime only.
# pylint: disable=import-error
import voluptuous as vol

from homeassistant.config_entries import (
    ConfigEntry,
    ConfigFlow,
    ConfigFlowResult,
    OptionsFlow,
)
from homeassistant.const import (
    CONF_HOST,
    CONF_PASSWORD,
    CONF_PORT,
    CONF_SSL,
    CONF_USERNAME,
    CONF_VERIFY_SSL,
)
from homeassistant.core import callback
from homeassistant.helpers import config_validation as cv
from homeassistant.helpers.aiohttp_client import async_get_clientsession
from homeassistant.helpers.selector import (
    BooleanSelector,
    TextSelector,
    TextSelectorConfig,
    TextSelectorType,
)
from homeassistant.helpers.service_info.zeroconf import ZeroconfServiceInfo

from .api import (
    PixelixAuthError,
    PixelixClient,
    PixelixConnectionError,
    PixelixError,
)
from .const import (
    CONF_INCLUDE_PRERELEASES,
    DEFAULT_PASSWORD,
    DEFAULT_PORT,
    DEFAULT_USERNAME,
    DOMAIN,
    HTTPS_PORT,
)
from .recovery import async_reload_after_install, get_install_lock
from .validation import normalize_name

###############################################################################
# Variables
###############################################################################
PASSWORD_SELECTOR = TextSelector(
    TextSelectorConfig(type=TextSelectorType.PASSWORD)
)

CREDENTIALS_SCHEMA = vol.Schema(
    {
        vol.Required(CONF_USERNAME, default=DEFAULT_USERNAME): str,
        vol.Required(CONF_PASSWORD, default=DEFAULT_PASSWORD): (
            PASSWORD_SELECTOR
        ),
    }
)

# The default web login is not offered again, because it was rejected.
REAUTH_SCHEMA = vol.Schema(
    {
        vol.Required(CONF_USERNAME): str,
        vol.Required(CONF_PASSWORD): PASSWORD_SELECTOR,
    }
)

USER_SCHEMA = vol.Schema(
    {
        vol.Required(CONF_HOST): str,
        vol.Required(CONF_PORT, default=DEFAULT_PORT): cv.port,
        # The device uses a self-signed certificate by default.
        vol.Optional(CONF_VERIFY_SSL, default=False): bool,
    }
).extend(CREDENTIALS_SCHEMA.schema)

###############################################################################
# Classes
###############################################################################


# Home Assistant deprecated is_matching(), a flow does not implement it.
# pylint: disable-next=abstract-method
class PixelixConfigFlow(ConfigFlow, domain=DOMAIN):
    """Add a Pixelix device by mDNS discovery or by its host name or IP.

    A device is identified by its device id (ESP chip id) which it reports
    in the REST status. The IP address and host name are never used as
    unique id. Therefore both manual setup and mDNS discovery produce the
    same unique id.
    """

    VERSION = 2

    def __init__(self) -> None:
        """Create the flow.

        Args:
            self: The config flow instance.

        Returns:
            None.
        """
        self._host = ""
        self._port = DEFAULT_PORT
        self._ssl = False
        self._name = ""

    @staticmethod
    @callback
    def async_get_options_flow(config_entry: ConfigEntry) -> OptionsFlow:
        """Get the options flow of a config entry.

        Args:
            config_entry: The config entry of the device.

        Returns:
            The options flow.
        """
        del config_entry

        return PixelixOptionsFlow()

    async def async_step_user(
        self, user_input: dict[str, Any] | None = None
    ) -> ConfigFlowResult:
        """Add a device by manual input.

        Args:
            self: The config flow instance.
            user_input: The form input. It is None for the first call,
                which shows the form.

        Returns:
            The form, or the created config entry.
        """
        errors: dict[str, str] = {}

        if user_input is not None:
            error: str | None = "invalid_host"
            device_id = ""
            hostname: str | None = None

            try:
                host, port, use_ssl = _parse_host(
                    user_input[CONF_HOST], user_input[CONF_PORT]
                )
            except ValueError:
                host = user_input[CONF_HOST]
                port = user_input[CONF_PORT]
                use_ssl = False
            else:
                # The form shows the normalized values on an error.
                user_input = {
                    **user_input,
                    CONF_HOST: host,
                    CONF_PORT: port,
                    CONF_SSL: use_ssl,
                    CONF_VERIFY_SSL: user_input.get(CONF_VERIFY_SSL, False),
                }
                error, device_id, hostname = await self._async_authenticate(
                    host,
                    port,
                    user_input[CONF_USERNAME],
                    user_input[CONF_PASSWORD],
                    use_ssl=use_ssl,
                    verify_ssl=user_input[CONF_VERIFY_SSL],
                )

            if error is None:
                await self.async_set_unique_id(normalize_name(device_id))
                self._abort_if_unique_id_configured(
                    updates={
                        CONF_HOST: host,
                        CONF_PORT: port,
                        CONF_SSL: use_ssl,
                        CONF_VERIFY_SSL: user_input[CONF_VERIFY_SSL],
                    }
                )
                # The host name names the device, the address may change.
                return self.async_create_entry(
                    title=hostname or host, data=user_input
                )
            errors["base"] = error

        return self.async_show_form(
            step_id="user",
            data_schema=self.add_suggested_values_to_schema(
                USER_SCHEMA, user_input
            ),
            errors=errors,
        )

    async def async_step_zeroconf(
        self, discovery_info: ZeroconfServiceInfo
    ) -> ConfigFlowResult:
        """Handle a device found by mDNS.

        The mDNS name is used as tentative title for the discovery step.
        The permanent unique id is determined from the device status when
        credentials are confirmed.

        An announcement never weakens an existing entry. It may change the
        host, and it may upgrade a plain entry to HTTPS if the device
        announces port 443. An entry which uses HTTPS keeps its port and
        scheme if it is announced on another port, and the certificate
        check of an entry is never changed.

        Args:
            self: The config flow instance.
            discovery_info: The mDNS service information of the device.

        Returns:
            The form to enter the web login.
        """
        name = discovery_info.name.removesuffix(f".{discovery_info.type}")
        host = _select_host(discovery_info)
        port = discovery_info.port or DEFAULT_PORT
        # The device announces its HTTPS port in the Pixelix service.
        use_ssl = HTTPS_PORT == port

        await self.async_set_unique_id(normalize_name(name))
        self._abort_if_unique_id_configured(
            updates=self._discovery_updates(host, port, use_ssl)
        )
        self._async_abort_entries_match({CONF_HOST: host})

        self._host = host
        self._port = port
        self._ssl = use_ssl
        self._name = name
        self.context["title_placeholders"] = {"name": name}

        return await self.async_step_discovery_confirm()

    async def async_step_discovery_confirm(
        self, user_input: dict[str, Any] | None = None
    ) -> ConfigFlowResult:
        """Ask for the web login of a discovered device.

        Args:
            self: The config flow instance.
            user_input: The form input. It is None for the first call,
                which shows the form.

        Returns:
            The form, or the created config entry.
        """
        errors: dict[str, str] = {}

        if user_input is not None:
            error, device_id, hostname = await self._async_authenticate(
                self._host,
                self._port,
                user_input[CONF_USERNAME],
                user_input[CONF_PASSWORD],
                use_ssl=self._ssl,
            )
            if error is None:
                await self.async_set_unique_id(normalize_name(device_id))
                self._abort_if_unique_id_configured(
                    updates=self._discovery_updates(
                        self._host, self._port, self._ssl
                    )
                )
                return self.async_create_entry(
                    title=hostname or self._name or device_id,
                    data={
                        CONF_HOST: self._host,
                        CONF_PORT: self._port,
                        CONF_SSL: self._ssl,
                        CONF_VERIFY_SSL: False,
                        CONF_USERNAME: user_input[CONF_USERNAME],
                        CONF_PASSWORD: user_input[CONF_PASSWORD],
                    },
                )
            errors["base"] = error

        return self.async_show_form(
            step_id="discovery_confirm",
            data_schema=self.add_suggested_values_to_schema(
                CREDENTIALS_SCHEMA, user_input
            ),
            description_placeholders={
                "name": self._name,
                "host": self._host,
            },
            errors=errors,
        )

    async def async_step_reauth(
        self, entry_data: Mapping[str, Any]
    ) -> ConfigFlowResult:
        """Start the reauthentication after the device rejected the login.

        Args:
            self: The config flow instance.
            entry_data: The data of the config entry.

        Returns:
            The form to enter the new web login.
        """
        del entry_data

        return await self.async_step_reauth_confirm()

    async def async_step_reauth_confirm(
        self, user_input: dict[str, Any] | None = None
    ) -> ConfigFlowResult:
        """Ask for the new web login and update the config entry.

        The config entry, its device and its unique id are kept.

        Args:
            self: The config flow instance.
            user_input: The form input. It is None for the first call,
                which shows the form.

        Returns:
            The form, or the abort result after the entry was updated.
        """
        entry = self._get_reauth_entry()
        errors: dict[str, str] = {}

        if user_input is not None:
            error, device_id, _ = await self._async_authenticate(
                entry.data[CONF_HOST],
                entry.data[CONF_PORT],
                user_input[CONF_USERNAME],
                user_input[CONF_PASSWORD],
                use_ssl=entry.data.get(CONF_SSL, False),
                verify_ssl=entry.data.get(CONF_VERIFY_SSL, False),
            )
            if error is None:
                # Do not store the login of another device in this entry.
                await self.async_set_unique_id(normalize_name(device_id))
                self._abort_if_unique_id_mismatch(reason="wrong_device")
                data_updates = {
                    CONF_USERNAME: user_input[CONF_USERNAME],
                    CONF_PASSWORD: user_input[CONF_PASSWORD],
                }
                if not get_install_lock(self.hass, entry.entry_id).locked():
                    return self.async_update_reload_and_abort(entry, data_updates=data_updates)
                # A reload now would replace the client of the running installation.
                self.hass.config_entries.async_update_entry(entry, data={**entry.data, **data_updates})
                self.hass.async_create_background_task(
                    async_reload_after_install(self.hass, entry.entry_id),
                    f"pixelix reload {entry.entry_id}",
                )
                return self.async_abort(reason="reauth_successful")
            errors["base"] = error

        return self.async_show_form(
            step_id="reauth_confirm",
            data_schema=self.add_suggested_values_to_schema(
                REAUTH_SCHEMA,
                user_input or {CONF_USERNAME: entry.data[CONF_USERNAME]},
            ),
            description_placeholders={
                "name": entry.title,
                "host": entry.data[CONF_HOST],
            },
            errors=errors,
        )

    def _discovery_updates(
        self, host: str, port: int, use_ssl: bool
    ) -> dict[str, Any]:
        """Select the data which a discovery may change in an existing entry.

        Args:
            self: The config flow instance.
            host: The address of the announced device.
            port: The announced port of the web server.
            use_ssl: True if the announced port is the HTTPS port.

        Returns:
            Only the host if the entry of the device already uses HTTPS and
            the device is not announced as HTTPS, because a discovery must
            not send the web login in cleartext. Otherwise the host, the
            port and the SSL flag.
        """
        entry = self.hass.config_entries.async_entry_for_domain_unique_id(
            DOMAIN, self.unique_id or ""
        )

        if entry is not None and entry.data.get(CONF_SSL, False) and not use_ssl:
            return {CONF_HOST: host}

        return {CONF_HOST: host, CONF_PORT: port, CONF_SSL: use_ssl}

    # pylint: disable-next=too-many-arguments,too-many-positional-arguments
    async def _async_authenticate(
        self,
        host: str,
        port: int,
        username: str,
        password: str,
        *,
        use_ssl: bool = False,
        verify_ssl: bool = False,
    ) -> tuple[str | None, str, str | None]:
        """Check the device and read its device id and host name.

        Args:
            self: The config flow instance.
            host: Host name or IP address of the device.
            port: Port of the web server of the device.
            username: Web login user.
            password: Web login password.
            use_ssl: True to talk to the device over HTTPS.
            verify_ssl: True to verify the certificate of the device. The
                device uses a self-signed certificate by default.

        Returns:
            The error key of the form, the device id of the device and the
            host name which the device reports. The error is None if the
            device is usable. Otherwise it is ``invalid_host`` (no URL can
            be built from the host), ``invalid_auth`` (login rejected),
            ``cannot_connect`` (device not reachable) or
            ``unexpected_response`` (the device is not a compatible Pixelix
            device). The device id is empty on error, the host name is None
            on error or if the device does not report one.
        """
        error = None
        device_id = ""
        hostname = None

        try:
            client = PixelixClient(
                async_get_clientsession(self.hass, verify_ssl=verify_ssl),
                host,
                port,
                username,
                password,
                use_ssl,
            )
            device_id = await client.async_get_device_id()
            hostname = client.hostname
        except ValueError:
            error = "invalid_host"
        except PixelixAuthError:
            error = "invalid_auth"
        except PixelixConnectionError:
            error = "cannot_connect"
        except PixelixError:
            error = "unexpected_response"

        return error, device_id, hostname


# Its methods come from the Home Assistant base class, which the lint job of the CI does not install.
# pylint: disable-next=too-few-public-methods
class PixelixOptionsFlow(OptionsFlow):
    """Change the options of a Pixelix device."""

    async def async_step_init(
        self, user_input: dict[str, Any] | None = None
    ) -> ConfigFlowResult:
        """Ask whether pre-releases are offered as firmware update.

        Args:
            self: The options flow instance.
            user_input: The form input. It is None for the first call,
                which shows the form.

        Returns:
            The form, or the entry which stores the options.
        """
        if user_input is not None:
            return self.async_create_entry(data=user_input)

        return self.async_show_form(
            step_id="init",
            data_schema=vol.Schema(
                {
                    vol.Required(
                        CONF_INCLUDE_PRERELEASES,
                        default=self.config_entry.options.get(
                            CONF_INCLUDE_PRERELEASES, False
                        ),
                    ): BooleanSelector(),
                }
            ),
        )

###############################################################################
# Functions
###############################################################################


def _parse_host(value: str, default_port: int) -> tuple[str, int, bool]:
    """Reduce the host which the user entered to a bare host and a port.

    A user tends to paste the address of the web interface. The scheme, a
    path and a trailing slash are removed. A port which is part of the host
    (``pixelix.local:8080``) replaces the port of the port field. An
    ``https://`` address selects HTTPS, and its port is 443 unless the
    address contains one or the port field was changed from its default.

    Args:
        value: The host as it was entered, e.g. ``http://192.168.1.10/``.
        default_port: The port to use if the host does not contain one.

    Returns:
        The host name or IP address without decoration, the port and
        whether the device is reached over HTTPS (``https://`` prefix or
        port 443).

    Raises:
        ValueError: The host is empty, or the port which is part of the
            host is not a port number.
    """
    host = value.strip()
    use_ssl = False
    port = default_port

    for prefix in ("http://", "https://"):
        if host.lower().startswith(prefix):
            host = host[len(prefix):]
            use_ssl = "https://" == prefix
            break

    host = host.split("/", 1)[0]
    if use_ssl and DEFAULT_PORT == port:
        port = HTTPS_PORT

    # An IPv6 address contains several colons and is not split.
    if 1 == host.count(":"):
        host, _, port_text = host.partition(":")
        port = int(port_text)
        if not 1 <= port <= 65535:
            raise ValueError(f"{port} is not a valid port.")

    if not host:
        raise ValueError("The host is empty.")

    return host, port, use_ssl or HTTPS_PORT == port


def _select_host(discovery_info: ZeroconfServiceInfo) -> str:
    """Select the address to talk to a discovered device.

    Args:
        discovery_info: The mDNS service information of the device.

    Returns:
        The first IPv4 address of the device. Without one, the host which
        Home Assistant selected.
    """
    for address in discovery_info.ip_addresses:
        if address.version == 4:
            return str(address)

    return discovery_info.host
