"""Constants of the Pixelix integration."""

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
from datetime import timedelta

###############################################################################
# Variables
###############################################################################
DOMAIN = "pixelix"

MANUFACTURER = "BlueAndi & Friends"
MODEL = "Pixelix"

SERVICE_NOTIFY = "notify"

# Fields of the notify action.
ATTR_MESSAGE = "message"
ATTR_DURATION = "duration"
ATTR_ICON_FILE_NAME = "icon_file_name"
ATTR_MELODY = "melody"
ATTR_VOLUME = "volume"

# Limits of the Pixelix firmware, see Topics.cpp and RTTTL.h. The text and
# the melody are checked by the firmware in bytes (strlen).
MAX_TEXT_BYTES = 256
MAX_MELODY_BYTES = 256
MAX_VOLUME = 10
MAX_UINT32 = 4294967295

# Default of the web server port. A device may use another one.
DEFAULT_PORT = 80

# Port of the web server if the device serves the web interface over HTTPS.
HTTPS_PORT = 443

# Default web login of a Pixelix device.
DEFAULT_USERNAME = "luke"
DEFAULT_PASSWORD = "skywalker"

REST_API_PATH = "/rest/api/v1"

# Timeout of a REST request in seconds.
REQUEST_TIMEOUT = 10

# Option: offer prereleases as update, too.
CONF_INCLUDE_PRERELEASES = "include_prereleases"

# Release catalog, published on GitHub Pages, and the page of a release.
CATALOG_URL = "https://blueandi.github.io/Pixelix/"
CATALOG_SCHEMA = 1
RELEASE_URL = "https://github.com/BlueAndi/Pixelix/releases/tag/"

# How often the release catalog is read.
CATALOG_UPDATE_INTERVAL = timedelta(hours=6)

# Ids (without the entry id) and translation keys of the repair issues of a
# firmware update.
ISSUE_UPDATE_INTERRUPTED = "update_interrupted"
ISSUE_UPDATER_UNSUPPORTED = "updater_unsupported"

# Timings of a firmware installation in seconds.
DOWNLOAD_TIMEOUT = 120
UPLOAD_TIMEOUT = 300
POLL_INTERVAL = 3
UPDATER_TIMEOUT = 90
APP_TIMEOUT = 180

###############################################################################
# Classes
###############################################################################

###############################################################################
# Functions
###############################################################################
