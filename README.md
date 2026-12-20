# LEGO Betlém

**A moving LEGO nativity with scheduled performances, QR donations and lighting.**

[Česky](README.cs.md) · [Operator guide (Czech)](docs/08-prvni-spusteni-wifi-a-test-plateb.md)

![Panoramic view of the LEGO nativity display](docs/images/betlem.jpg)

## The build

LEGO Betlém brings a brick-built nativity village to life. The original Arduino
Mega, its firmware, the LCD and the motors are still in service. An ESP32-S3
switches power to that unit through a relay and adds local web control. The Mega
runs the original motor sequences whenever the display is powered on.

- **Performances.** Start the display from the local web interface or schedule a
  run at a chosen minute each hour during operating hours.
- **QR donations.** Visitors donate using a payment QR code. The ESP32-S3 checks
  for incoming payments through the Fio API and can start the display when a
  donation arrives during operating hours.
- **Lighting.** Up to 18 channels follow a separate daily schedule, with
  adjustable effects and individual previews.

## Credits

**Petr Sedlář** created the LEGO nativity display. **Jakub Andrysek** extends
its technical setup, building on **Tyfoza’s** original eight-motor controller.
[Original project on the Tyfoza blog](https://tyfoza.github.io/posts/2022/12/ovladani-osmi-dc-motoru-zaroven/)

## A closer look

| The stable and figures | The village |
| :---: | :---: |
| <img src="docs/images/hlavni.jpg" width="320" alt="The LEGO stable with the nativity figures"> | <img src="docs/images/blok.jpg" width="320" alt="Brick-built village houses and figures"> |
