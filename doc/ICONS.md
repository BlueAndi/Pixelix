# PIXELIX <!-- omit in toc -->

![PIXELIX](./images/LogoBlack.png)

[![License](https://img.shields.io/badge/license-MIT-blue.svg)](http://choosealicense.com/licenses/mit/)

## Alternative Icons <!-- omit in toc -->

- [Purpose](#purpose)
- [Supported Image Formats](#supported-image-formats)
- [Previews](#previews)
- [Weather](#weather)
  - [Color Intense](#color-intense)
  - [Colorless](#colorless)
  - [Animated](#animated)
  - [Animated Contrast](#animated-contrast)
- [Others](#others)
  - [BTC Quote](#btc-quote)
- [Issues, Ideas And Bugs](#issues-ideas-and-bugs)
- [License](#license)
- [Contribution](#contribution)

## Purpose

In order to use alternative icons for plugins you simply have to replace the respective ```<iconName>.bmp``` or ```<iconName>.gif``` in the corresponding plugin folder. All plugins can be found in ```/lib/<PLUGIN-NAME>``` and their icons in ```/lib/<PLUGIN-NAME>/web```.

During building the filesystem image they will be automatically grabbed.

**Note** the name of the respective icon must not be changed!

In the following you find all available alternative icons classified according to plugin.

## Supported Image Formats

Every Pixelix board supports `.bmp` and `.gif` for icons and uploaded images. This
is the historical feature set and does not depend on the board.

`.png` and `.webp` (static and animated) are supported in addition, but **only on
boards which have PSRAM**. PNGdec, the PNG decoder, and libwebp, the WebP
decoder, both need more RAM and flash than fits the 4 MB boards this project
also supports, so the two formats are compiled in only where there is PSRAM to
spend. The icon page of a board without PSRAM therefore only offers `.bmp` and
`.gif`, and an upload of a `.png` or `.webp` file is refused.

The environments built with PNG and WebP support are:

- `adafruit_matrixportal_s3-HUB75-64x64`
- `adafruit_matrixportal_s3-HUB75-64x64-makapix`
- `esp32-s3-devkitc-1-n16r8v-LED-32x8`
- `esp32-s3-devkitc-1-n16r8v-LED-32x16`
- `lilygo-t-display-s3-TFT-32x8`
- `lilygo-t-display-s3-TFT-64x16`
- `lilygo-t-display-s3-TFT-64x16-makapix`
- `native` (the host simulator)

Every other environment in [platformio.ini](../platformio.ini) builds with
`.bmp` and `.gif` only.

A few PNG files will be refused even on a board which has both formats, and
knowing why saves a round trip to the device log:

- **Interlaced (Adam7) PNGs are refused.** Interlacing is a checkbox in many
  export dialogs, and PNGdec does not support it.
- **16 bit per sample PNGs are refused.** Only 1, 2, 4 and 8 bit per sample are
  decoded.
- **A wide PNG with an alpha channel is refused as "too big", well below any
  practical icon size.** This is not a Pixelix size policy; it works around a
  line-buffer overflow inside PNGdec itself. Depending on the pixel format, the
  width at which this kicks in is roughly: 317 px for truecolor with alpha, 422
  px for truecolor, 633 px for gray with alpha, 1266 px for 8 bit grayscale or
  indexed. The largest display this firmware drives is 64 px wide, so an
  ordinary icon is never affected — only an unusually large image uploaded by
  mistake.
- An animated WebP is shown with the loop count the file itself carries; an
  animated GIF always loops forever, which is a visible difference if the same
  loop count is intended for both.

## Previews

The previews show every pixel of an icon as a LED dot. Create them with ```doc/images/icons/create_preview.py```, which needs Pillow (```pip install pillow```). It takes icon files or directories and writes the previews into the ```preview``` directory of the icon set; a static icon gets a PNG preview, an animated GIF an animated GIF preview.

```bash
python doc/images/icons/create_preview.py doc/images/icons/weather/ColorLess --exclude "hum*" --exclude "uvi*" --exclude "wind*" --exclude "openWeather*"
```

## Weather

The weather icon sets can be used by the OpenWeatherPlugin and the OpenMeteoPlugin. Every set provides 8x8 and 16x16 icons, named by the OpenWeather icon ids plus the OpenMeteo only ones (drizzle, hail and sleet).

Apply a set with the ```apply.bat``` in its folder, which runs ```doc/images/icons/weather/apply_weather_icons.py```:

```bash
apply.bat                  # OpenWeatherPlugin
apply.bat OpenMeteoPlugin  # OpenMeteoPlugin
```

The script copies the icons into the plugin and updates the file types in its ```pixelix.json```, because only the files listed there get into the filesystem image. The OpenMeteoPlugin shows the broken clouds icon (04) for overcast sky (03). The plugin logo is kept.

### Color Intense

|                                                             |                                                             |                                                                     |                                                               |                                                                 |
| ----------------------------------------------------------- | ----------------------------------------------------------- | ------------------------------------------------------------------- | ------------------------------------------------------------- | --------------------------------------------------------------- |
| ![01d](./images/icons/weather/ColorIntense/preview/01d.png) | ![01n](./images/icons/weather/ColorIntense/preview/01n.png) | ![02d](./images/icons/weather/ColorIntense/preview/02d.png)         | ![02n](./images/icons/weather/ColorIntense/preview/02n.png)   | ![03](./images/icons/weather/ColorIntense/preview/03.png)       |
| ![04](./images/icons/weather/ColorIntense/preview/04.png)   | ![09d](./images/icons/weather/ColorIntense/preview/09d.png) | ![09n](./images/icons/weather/ColorIntense/preview/09n.png)         | ![10](./images/icons/weather/ColorIntense/preview/10.png)     | ![11](./images/icons/weather/ColorIntense/preview/11.png)       |
| ![13](./images/icons/weather/ColorIntense/preview/13.png)   | ![50](./images/icons/weather/ColorIntense/preview/50.png)   | ![drizzle](./images/icons/weather/ColorIntense/preview/drizzle.png) | ![hail](./images/icons/weather/ColorIntense/preview/hail.png) | ![sleet](./images/icons/weather/ColorIntense/preview/sleet.png) |

Find them here: [./images/icons/weather/ColorIntense/](./images/icons/weather/ColorIntense/)

Designed by [NSD4rKn3SS](https://github.com/NSD4rKn3SS). The 16x16 icons are scaled up from the 8x8 icons.

### Colorless

|                                                          |                                                          |                                                                  |                                                            |                                                              |
| -------------------------------------------------------- | -------------------------------------------------------- | ---------------------------------------------------------------- | ---------------------------------------------------------- | ------------------------------------------------------------ |
| ![01d](./images/icons/weather/ColorLess/preview/01d.png) | ![01n](./images/icons/weather/ColorLess/preview/01n.png) | ![02d](./images/icons/weather/ColorLess/preview/02d.png)         | ![02n](./images/icons/weather/ColorLess/preview/02n.png)   | ![03](./images/icons/weather/ColorLess/preview/03.png)       |
| ![04](./images/icons/weather/ColorLess/preview/04.png)   | ![09d](./images/icons/weather/ColorLess/preview/09d.png) | ![09n](./images/icons/weather/ColorLess/preview/09n.png)         | ![10](./images/icons/weather/ColorLess/preview/10.png)     | ![11](./images/icons/weather/ColorLess/preview/11.png)       |
| ![13](./images/icons/weather/ColorLess/preview/13.png)   | ![50](./images/icons/weather/ColorLess/preview/50.png)   | ![drizzle](./images/icons/weather/ColorLess/preview/drizzle.png) | ![hail](./images/icons/weather/ColorLess/preview/hail.png) | ![sleet](./images/icons/weather/ColorLess/preview/sleet.png) |

Find them here: [./images/icons/weather/ColorLess/](./images/icons/weather/ColorLess/)

Designed by [BlueAndi](https://github.com/BlueAndi)

### Animated

|                                                         |                                                         |                                                                 |                                                           |                                                             |
| ------------------------------------------------------- | ------------------------------------------------------- | --------------------------------------------------------------- | --------------------------------------------------------- | ----------------------------------------------------------- |
| ![01d](./images/icons/weather/Animated/preview/01d.gif) | ![01n](./images/icons/weather/Animated/preview/01n.gif) | ![02d](./images/icons/weather/Animated/preview/02d.gif)         | ![02n](./images/icons/weather/Animated/preview/02n.gif)   | ![03](./images/icons/weather/Animated/preview/03.gif)       |
| ![04](./images/icons/weather/Animated/preview/04.gif)   | ![09d](./images/icons/weather/Animated/preview/09d.gif) | ![09n](./images/icons/weather/Animated/preview/09n.gif)         | ![10](./images/icons/weather/Animated/preview/10.gif)     | ![11](./images/icons/weather/Animated/preview/11.gif)       |
| ![13](./images/icons/weather/Animated/preview/13.gif)   | ![50](./images/icons/weather/Animated/preview/50.gif)   | ![drizzle](./images/icons/weather/Animated/preview/drizzle.gif) | ![hail](./images/icons/weather/Animated/preview/hail.gif) | ![sleet](./images/icons/weather/Animated/preview/sleet.gif) |

Find them here: [./images/icons/weather/Animated/](./images/icons/weather/Animated/)

Designed by [ddijanic](https://github.com/ddijanic). The 16x16 icons are drawn in the same style.

### Animated Contrast

|                                                                 |                                                                 |                                                                         |                                                                   |                                                                     |
| --------------------------------------------------------------- | --------------------------------------------------------------- | ----------------------------------------------------------------------- | ----------------------------------------------------------------- | ------------------------------------------------------------------- |
| ![01d](./images/icons/weather/AnimatedContrast/preview/01d.gif) | ![01n](./images/icons/weather/AnimatedContrast/preview/01n.gif) | ![02d](./images/icons/weather/AnimatedContrast/preview/02d.gif)         | ![02n](./images/icons/weather/AnimatedContrast/preview/02n.gif)   | ![03](./images/icons/weather/AnimatedContrast/preview/03.gif)       |
| ![04](./images/icons/weather/AnimatedContrast/preview/04.gif)   | ![09d](./images/icons/weather/AnimatedContrast/preview/09d.gif) | ![09n](./images/icons/weather/AnimatedContrast/preview/09n.gif)         | ![10](./images/icons/weather/AnimatedContrast/preview/10.gif)     | ![11](./images/icons/weather/AnimatedContrast/preview/11.gif)       |
| ![13](./images/icons/weather/AnimatedContrast/preview/13.gif)   | ![50](./images/icons/weather/AnimatedContrast/preview/50.gif)   | ![drizzle](./images/icons/weather/AnimatedContrast/preview/drizzle.gif) | ![hail](./images/icons/weather/AnimatedContrast/preview/hail.gif) | ![sleet](./images/icons/weather/AnimatedContrast/preview/sleet.gif) |

Find them here: [./images/icons/weather/AnimatedContrast/](./images/icons/weather/AnimatedContrast/)

Animated version of the default icons with their contrast optimized colors.

## Others

### BTC Quote

| Name                    | Author                                      | Preview                                                                    | Location                                                                     |
| ----------------------- | ------------------------------------------- | -------------------------------------------------------------------------- | ---------------------------------------------------------------------------- |
| BTC Quote               | [flcu](https://github.com/flcu)             | ![BTC_USD](./../doc/images/icons/BTCQuote/preview/btc_usd.png)             | [./images/icons/BTCQuote/](./images/icons/BTCQuote/)                         |
| BTC Quote Color Intense | [NSD4rKn3SS](https://github.com/NSD4rKn3SS) | ![BTC_USD](./../doc/images/icons/BTCQuoteColorIntense/preview/BTC_USD.png) | [./images/icons/BTCQuoteColorIntense/](./images/icons/BTCQuoteColorIntense/) |

## Issues, Ideas And Bugs

If you have ideas or found a bug, create an [issue](https://github.com/BlueAndi/Pixelix/issues). If you want to fix it yourself, clone the repository and open a pull request.

## License

The whole source code is published under the [MIT license](http://choosealicense.com/licenses/mit/).
Consider the different licenses of the used third party libraries too!

## Contribution

Unless you explicitly state otherwise, any contribution intentionally submitted for inclusion in the work by you, shall be licensed as above, without any
additional terms or conditions.
