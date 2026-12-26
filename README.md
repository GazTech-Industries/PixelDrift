<p align="center">
  <img src="docs/images/pixeldrift-logo.svg" alt="PixelDrift" width="480">
</p>

# PixelDrift

PixelDrift is an addressable LED lighting controller for RC drift cars. 

### PixelDrift is for you if:
  - You want to be able to control colour, brightness and effects of your car's lights
  - You would like an exhaust that reacts to your throttle input
  - You like the idea of working brake and reverse lights
  - You want to run underglow with cool effects 
  - You are happy to undertake some soldering to connect the LED's together
  - You don't have any code experience and want a controller you can customise from your phone

### PixelDrift is not for you if: 
  - You want to use standard LED lights
  - You don't have the ability to solder - there is currently no pre-made kit. 


### As a very condensed overview: 
  A small microcontroller (ESP32-S3) reads the car's receiver signals (SBUS, iBUS (from v1.24.0), Sanwa SSL or
  PWM) and drives addressable LEDs for the headlights, sidelights, brake, reverse and turn lights,
  the exhaust flame, underglow and a spectator (FD) light bar. 

  Everything is set up from a phone: the car opens its own Wi-Fi network at power-up and serves 
  a settings page at **http://192.168.4.1**.

---

- [Getting started](#getting-started)
- [Features](#features)
- [Light Installation tips](#light-installation-tips)
- [The web page](#the-web-page)
- [Receivers](#receivers)
- [Hardware and wiring](#hardware-and-wiring)
- [Building the firmware](#building-the-firmware)
- [Installing and updating firmware](#installing-and-updating-firmware)
- [DIY Hardware](#diy-hardware)
- [Version numbers](#version-numbers)
- [Settings file and API](#settings-file-and-api)
- [Developer switches in main.cpp](#developer-switches-in-maincpp)
- [Troubleshooting](#troubleshooting)
- [Project layout](#project-layout)
- [History](#history)
- [Licence](#licence)

---
[Full documenation](https://pixeldrift-docs-56399819-docs.gitdoc.ai/documentation)
---

## Getting started

This project is designed to work with addressable LED lights. As a brief overview, the steps you will
need to take to get this to a functioning lighting setup are: 

### 1. Install the firmware

- **Install the firmware and configure the controller**
  The firmware should be pre-installed on the controller. If not, follow the instructions [Installing and updating firmware](#installing-and-updating-firmware). 
  Once the firmware is loaded, join the car's Wi-Fi, open **http://192.168.4.1**, setup the options you would like to use. 

- **Updates (over Wi-Fi):** once the car runs PixelDrift, download the board's app file
  (`pixeldrift-<board>-v<version>.bin`, not the `-factory` one) from
  [Releases](https://github.com/GazTech-Industries/PixelDrift/releases), then on the car's page go to
  *Setup > Firmware*, **Choose firmware.bin...** and **Install**. Settings and profiles are kept.

- **First install (over USB):** open the
  **[PixelDrift install page](https://gaztech-industries.github.io/PixelDrift/)** in **Chrome or
  Edge** on a computer (other browsers can't talk to USB devices). Pick your board, plug it in and
  press **Install**. If the board doesn't show up, hold **BOOT** and press **RESET** to put it in
  download mode.
  - **ESP32-S3 SuperMini**: a bare SuperMini wired by hand.
  - **PixelDrift PCB rev 1.0**: a SuperMini on the PixelDrift carrier board.

  Both are ESP32-S3s, so the page can't tell them apart: pick the one you have.

More in [Installing and updating firmware](#installing-and-updating-firmware).

### 2. Plan the LED's

- **Plan the Installation of LEDs into the Car**
  There are a number of different style LED's that can be installed, such as small single LED PCB's, single 5mm LED's, multi LED strips. 
  It is a good idea to plan the installation before you go ahead - and PixelDrift can help you with that. Load the firmware, load a lighting
  preset, and have a look at the lamp order. This will help you plan which LED's you want and where to place them. 

- **Connect to the controller**
  To allow you to plan, you can power the controller via its USB port - either from a computer, a phone charger, or a battery bank. 
  **Note - LED's are not powered from the USB port so they will not light until the unit is powered by a battery**
  Connect to the controller's Wi-Fi and go to the settings page at **http://192.168.4.1**.

- **Set up the LED outputs (Setup screen)**
  Under **LED outputs**, set each output's **pin**, **LED count** and **chipset**: Car strip RGBW part,
  Car strip RGB part, Underglow and Spectator lights (an output you don't use can have 0 LEDs or be
  **Unassigned**). On the PixelDrift PCB the pins are named after their place on the J17 socket. Pins,
  counts and chipsets need a reboot.   

- **Lay out the lamps (Lamps screen)**
  The lamp list runs in strip order, starting at the controller: one lamp per LED. Start from a
  **body-kit preset** (JDM drift, US with side markers or Simple) or build the list yourself, then give
  each lamp a **type** (headlight, brake light, turn left...) and its colours. Include spare LEDs at the
  end of the strip as *Other*. Adding or removing lamps needs a reboot. 
  **The order of the LED's is important. Data is sent to them one after the other**

### 3. Install and connect the LED's

- **Install LEDs into the Car**
  There are a number of different style LED's that can be installed, such as small single LED PCB's, single 5mm LED's, multi LED strips. 
  These will need wiring with a +5V, Data and Ground. See [Light Installation tips](#light-installation-tips) for instructions. 

- **Connect the LEDs to the controller**
  If you have an official version of PixelDrift hardware, you will need to solder the LED harness to the LED's, then plug into the controller.
  We recommend the use of a magnetic connector to provide the connection between the controller and the body. STL files to fit chassis will be added 
  to this repo.  
  For DIY setups, refer to [DIY Hardware](#diy-hardware)

- **Connect the RX to the controller**
  You will need to provide a signal from your receiver to enable PixelDrift to work correctly. At a minimum, a throttle signal is required.
  The use of RC serial protocols allows up to 8 channels over a single wire and these can be assigned to control switching lights on and off, 
  changing colours, flashing high beams, etc. 
  On the PixelDrift PCB the receiver plugs into J18 (signal and ground only: the receiver stays powered
  from the ESC). See [PixelDrift PCB rev 1.0](#pixeldrift-pcb-rev-10).

- **Connect the controller to the main battery pack**
  PixelDrift is designed to work with a 2S to 4S lipo.
  It has been designed to connect directly to the battery - so that the power delivered by your ESC to your RX / Gyro / Servo is not affected.  
  As with ESC's, this is not polarity protected. Connecting this backwards will result in the release of the magic smoke - without it, the
  board will not work. On the PixelDrift PCB, solder the battery lead to the J6 pads (the + pad is marked).


### 4. Connect to the car

1. Power the car. Within **2 minutes** (*Seconds to join after power-up*, 120 s by default), join
   its Wi-Fi from a phone: **PixelDrift-XXXX**, where the last four characters come from the
   board's MAC address. It's an open network until you set a password.
2. Open **http://192.168.4.1**. If the phone asks whether to stay on a network with no internet,
   say yes. If the page doesn't load, turn mobile data off for a moment.
3. The **welcome page** shows the build version, **Load and drive** buttons for the two profiles used
   last, and **Settings**. Tap **Settings**.

If nobody joins within the 2 minutes, Wi-Fi turns off. Once a phone has
joined, Wi-Fi stays on (and the lights keep running from the receiver) until you press **Done**,
use a profile button on the welcome page, or power off. There is no idle timeout.

**Turning Wi-Fi back on**: while Wi-Fi is off, press the board's **BOOT** button (GPIO0 on the
ESP32-S3 boards; from v1.21.0). The access point opens again just as at power-up, for the same
*Seconds to join*, and the status LED breathes blue. The button does nothing while Wi-Fi is on, and
it isn't read at power-up: holding BOOT while powering up still puts the ESP32 in its USB download
mode, as it always has, and a button held since power-up only counts once it has been let go.

### 5. Test the lamps 
  The status page will show you where each lamp is currently placed on the body. 
  The lamps page will show you where each lamp is placed on the strip 

  - **Test the colour order**
    Run Test the colour order on each output:
    the page lights it red, then green, asks what you saw and fixes the order for you. See
    [LED outputs](#led-outputs).

  - **Flash each lamp in strip order**
    On the Status screen, Flash each lamp in strip order walks along the strip so you can check the wiring and the count. See
    [Lights](#lights).

  - **Test the IDLE car status**
    On the Status screen turn on **Lights on**. This lights every lamp in its Running colour, as if the lights switch were on. 
    Make sure that all the lamps are in the right place and the right colour. If not, you may need to check the lamp order
    and the strip colour order. 


### 6. Pick the receiver (RC screen)

Under **Receiver**, choose **SBUS**, **Sanwa SSL** or **PWM** and the number of channels, then tap
**Reboot now** in the banner. Rejoin the Wi-Fi afterwards. Wiring for each type is in
[Receivers](#receivers) and [Default pins](#default-pins).

### 7. Calibrate the RC channels (RC screen)

1. Under **Channel ranges**, tap **Learn ranges from the transmitter**.
2. Move every stick, trigger, wheel and switch to both ends.
3. Let go of the throttle and steering, then tap **Save ranges**. Throttle and steering neutral are
   measured again as you save.
4. Check the **Deadband** (2 % throttle and 2 % steering by default). Raise it if the car shows
   braking or turning with the sticks let go.
5. Under **Switches and knobs**, give each aux channel its job (lights on / off, high beam flash,
   underglow mode, underglow knob, spectator lights) and its number of switch positions.
6. If steering, throttle or a switch works backwards (the turn signals flash on the wrong side, say),
   flip that channel under **Reverse channels** at the bottom.

With a PWM receiver, leave the sticks centred while the car powers up: throttle and steering
neutral are learned in the first half second. More in [RC](#rc).

### 8. Colours, features and timings

- **Colours screen**: each colour slot (headlight, brake, turn...) and the **Underglow** card. With
  **Show on the car** on, the car lights only what uses the colour you're editing.
- **Setup screen**: **Features** (turn signals, underglow, spectator lights, hazards when idle,
  HID-style headlights), **Timings**, the **Power limit** for your 5 V supply, and on the PCB the
  **Battery** cut-off.
- **Wi-Fi** (Setup): an optional password and your own end for the network name, e.g.
  `PixelDrift-S15`. Both need a reboot.

These changes show on the car straight away and are saved about a second later.

### 9. Save a profile and drive

1. On the Setup screen, under **Profiles**, type a name (the car or body, say) and save. Up to 8
   profiles; they keep everything except the Wi-Fi, page layout, power limit, battery, LED driver
   and board RGB LED settings, and they survive a factory reset.
2. Press **Done, back to driving** at the top of the Status screen. Wi-Fi turns off and the lights
   carry on.

Next time, the welcome page's **Load and drive** buttons load one of your last two profiles and go
straight to driving. **Export settings** (Setup > Backup) saves a copy of the settings to your phone.

---

## Features

### Lights

The car's lamps are one list, in the order they are wired along the strip. Each lamp has a name, a
**type** and three colours: **Running** (lights on), **Function** (the lamp is doing its job) and
**Dark** (lights off). The code works on types, never names, so a car can have as many lamps of
each type as it likes (up to 64 lamps).

| Type | Function colour shows when |
|---|---|
| Headlight | High beams (an aux switch). Fades in when the lights come on |
| Sidelight | Not used while driving; can flash with the hazards |
| Brake light | Braking |
| Reverse light | Reversing; can flash with the hazards |
| Turn left / Turn right | Steering past 30° that way (with Turn signals on); can flash with the hazards |
| Exhaust | Turbo: a random flame flicker around the Exhaust colour's hue, brighter with more throttle (Exhaust brightness 0: no flame) |
| Fog light | Not used yet |
| Other | Running and Dark colours only (side markers, spare LEDs) |
| Status LED | Shows how the controller is doing instead of its colours (see *Status LED* below) |

Colours are **named colour slots** (headlight, high beam, sidelight, DRL, reverse, turn, fog,
hazard front, hazard rear, brake, brake dim, exhaust, underglow 1, underglow 2, knob colour,
spectator idle / throttle / brake). Lamps refer to a slot, so changing "brake" changes every brake
lamp at once.

### Driving states

The throttle channel gives the car's state:

- **Driving**: throttle above 5 % (drops back under 3 %, so it can't flicker at the edge).
- **Turbo**: throttle above the turbo trigger (50 % by default). The exhaust lamps flicker like a
  flame, with the odd blue flash.
- **Braking**: the first push back from driving. Brake lamps show their Function colour.
- **Reversing**: back to neutral, then back again (like most ESCs). Reverse lamps light.
- **Idle**: no throttle.

Throttle and steering have a **deadband** around neutral (2 % and 2 % by default, set on the RC
page), so a stick resting slightly off centre doesn't brake, drive or steer.

If steering, throttle or a switch works the wrong way round (the turn signals flash on the wrong
side, say), reverse that channel on the RC page. It applies to every receiver type, after the
channel ranges, so everything that reads the channel follows it.

### Lights on and off

- With an aux channel set to **Lights on / off**, the switch turns the lights on and off.
- Without one (3-channel setups, or a PWM receiver with nothing on Aux 1), the lights come on at power-up and with any
  throttle, and go off after the throttle has been idle for **Lights off when idle** (60 s by
  default).
- **HID-style headlights**: when the lights come on, headlights fade up past full brightness and
  then settle to their Running colour. Without it they fade up to their own brightness. They fade
  out when the lights go off.
- **High beam flash** on an aux switch shows the headlights' Function colour.
- The **LED power switch** pin goes high while the lights are on, while a turn signal or a lamp's Dark
  colour shows with them off, or while the page is lighting LEDs, for a MOSFET or switch on the LED
  supply. The PixelDrift PCB has no LED power switch, so its build has none and the page doesn't show one.

### Hazards

With **Hazards when idle** on and the lights on, the hazards start after the throttle has been
idle for 30 s (adjustable), flashing every 500 ms. Any throttle stops them.

**Flash with the hazards** (under the switch) picks which lamp types flash: **Sidelights**,
**Turn signals** and **Reverse lights**, any one, two or all three (sidelights and reverse lights
by default). Lamps at the front flash the *hazard front* colour and lamps at the back the
*hazard rear* colour. Front or back comes from the lamp's place on the car view if it has one,
else its name (`LF_` / `RF_` / `LR_` / `RR_` at the start, or *front*, *rear* or *back* in it),
else its type (brake and reverse lights at the back, the rest at the front). Each lamp's Lamps
screen says which colour it flashes. With turn signals picked, both sides flash together and the
hazards win over the steering. This works whether or not the Turn signals feature is on.
In `config.json`: `"features": {"hazardLamps": {"sidelights": true, "turnSignals": false, "reverse": true}}`.

### Turn signals

With **Turn signals** on, Turn left / Turn right lamps flash while the wheels are turned past 30°
(they stop back under 25°). The flash always starts on.

### Underglow

An underglow strip on its own output (up to 60 LEDs, an even number: it is mirrored as two
sides, each starting at the front). With the **Underglow** feature on it lights with the main lights.
An aux channel set to **Underglow mode** runs an effect for each switch position, picked on the RC
screen (from v1.6.0; before that the list below was fixed). The defaults:

| Position | Effect |
|---|---|
| 1 | Off |
| 2 | Solid, Underglow 1 |
| 3 | Knob colour (its hue set by an aux knob mapped to **Underglow knob**) |
| 4 | Comet: comets running along both sides |
| 5 | Rainbow march |
| 6 | Rainbow wave |
| 7 | Knob colour |
| 8 | Steering dimmer: steer right / left to brighten / dim; it flashes at the limit |
| 9 | Off |

The effects to pick from: Off, Solid Underglow 1, Solid Underglow 2, Knob colour, Steering dimmer, Comet, Rainbow
march, Rainbow wave, Two-colour fade (Underglow 1 at the front blending into Underglow 2 at the
back) and Colour cycle (the whole underglow slowly cycling through every colour).

Without an underglow switch it shows the **Underglow mode** effect (default Solid, Underglow 1)
whenever the lights are on. That is the case when no channel on the RC screen is set to **Underglow
mode**: for example a Sanwa receiver, whose only aux channel is CH4, or a PWM receiver without its
aux wires. Pick it at the top of the Colours screen's **Underglow** card or under **Switches and
knobs** on the RC screen. Both say whether it is in use right now, or which channel's switch (and
position) is picking the effect instead. Its three colours, one brightness
for every effect, the brightness limit and the effect speed are on the Colours screen's
**Underglow** card. While a knob turns the Knob colour's hue, the card's Hue slider is greyed out and
follows the knob; its saturation still comes from the card. An aux channel mapped to **Underglow knob** turns either the Knob colour's hue
or the brightness of every effect (from off to the limit), picked on the RC screen. The colours' hue and saturation are used; the brightness is the card's. The
Steering dimmer moves the same brightness, and it is saved in `config.json` when the steering is let
go (before v1.6.0 it was kept in NVS; the first boot on 1.6.0 moves it across). While an underglow knob sets the brightness,
the Steering dimmer leaves it to the knob.

### Spectator lights

A short bar of LEDs on its own output (1 to 20 LEDs, 5 by default) that shows the crowd what the
throttle is doing:

- **Idle**: the whole bar in the *spectator idle* colour (blue).
- **Throttle**: fills in the *throttle* colour (green) as the throttle opens. From **Spectator bar
  full at** (80 %) every LED is lit and the last one flashes.
- **Brake**: fills in the *brake* colour (red). At full brake every other LED (1st, 3rd, 5th...)
  flashes while the others stay lit.
- **Turbo**: above **Spectator turbo flash** (95 %) the whole bar flashes. 101 % turns this off.
- **Off**: the bar goes dark with the main lights, or with an aux switch set to **Spectator lights
  on / off**.

### Receiver lost

If no good frame arrives for 500 ms, and from power-up until the first frame, the receiver counts
as lost. For SBUS a frame isn't good while the receiver sets its failsafe flag or its "lost frame"
flag (a receiver that has lost the transmitter keeps sending frames, with the last or failsafe stick
positions). A receiver that sets "lost frame" on frames whose sticks are moving is misusing the flag,
so from then on only its failsafe flag counts. A PWM receiver counts as lost when it stops sending
throttle pulses (CH2): steering and the aux wires don't count.
The car is treated as **stopped and straight**, and the aux switches keep their last positions, so
the lights stay as they were and the normal idle behaviour (including idle hazards) carries on.
There are deliberately no special "signal lost" hazards. The RC page shows *No receiver signal* with
the reason, and under it a line on the serial link: frames per second, lost frames, the failsafe
flag, broken frames skipped and serial errors on the RX pin.

### LED power limit

One 5 V supply (the BEC) feeds the LEDs and the board, so if the LEDs ask for more current than it
can give, the 5 V sags and the board resets. Before every frame is sent the firmware works out the
current it would draw from the colours (WLED-style, but counting the white channel of RGBW LEDs):
each output's **mA per LED** (one LED with every channel at full) scaled by its colour values and
the brightness cap, plus about 1 mA per dark LED and the board's own current. If that's over the
**limit** (2000 mA by default), the frame is dimmed just enough to fit. With **Keep the car lamps
bright** (on by default) the underglow and spectator bar dim first and the car lamps only dim once
those are dark; without it everything dims together. The Status screen shows the estimate and how
far the LEDs are dimmed. Set on *Setup > Power limit* (from v1.7.0); 0 turns it off. It's an
estimate from typical figures, not a measurement, so leave some margin under what the supply can
give all the time.

### Low-battery cutoff (PixelDrift carrier board)

Builds with `BATT_VOLTAGE_LVC` (on by default for `pixeldrift_rev-1_0`, from v1.16.0) measure the battery on
GPIO9 through the board's 100k / 15k divider. The cells (2S to 4S) are worked out 2 s after the battery is
connected (up to 9.0 V is a 2S, up to 13.25 V a 3S), or set on *Setup > Battery*. Once the pack has stayed under the **cut-off** (3.40 V a cell by default)
for 10 s, the lights go off, the board's RGB LED flashes red three times, the LED data lines are held low and
the ESP32 goes into deep sleep. Only switching off and on again (or the reset button) wakes it.

The ESP32-S3's ADC is noisy and a few percent out, so the firmware averages 6 of every 8 readings each 20 ms
using the chip's factory calibration, and the cut-off goes by a reading that falls slowly (8 s) and recovers
quickly (1 s): the pack dipping while the motor or the LEDs pull hard doesn't count, a pack that stays low does.
The 10 s wait only starts again once the reading is 50 mV a cell back over the line. *Setup > Battery* can
correct the reading against a meter (up to ±10%). Under about 4.5 V there's no battery (the board is on USB
power) and nothing is cut off. The board has no LED power switch, so the strips' idle current (about 1 mA an
LED) and the BEC still draw from the battery while it sleeps: unplug the battery soon after a cut-off.

### Status LED

Set any lamp's type to **Status LED** (usually a spare LED at the end of a strip, from v1.8.0) and it
shows how the controller is doing. If more than one applies it shows the first in this list:

| LED | Meaning |
|---|---|
| Purple, fast flash | A firmware update is arriving over Wi-Fi |
| Red | The power limit is dimming the LEDs (held for 2 s after it stops) |
| Orange | No receiver signal: nothing arriving (wiring, power, binding) |
| Orange, flashing | The receiver is sending, but says it has lost the transmitter (SBUS failsafe or lost frames) |
| Blue | Wi-Fi on, a phone (or laptop) is joined |
| Blue, breathing | Wi-Fi on, waiting for a phone |
| Green | Driving: Wi-Fi off and the receiver signal good |

It has its own **brightness** (50 of 255 by default, set on the lamp's card), which the brightness
limits don't dim, and it stays lit with the lights off (the LED power switch stays on while there's
a status LED on the strip). The Status screen shows what it's showing.

**On the board's own RGB LED** (ESP32-S3 SuperMini, from v1.13.0): the SuperMini's built-in WS2812
(GPIO48) shows the same colours, at the same brightness, with or without a status lamp on the strip.
It's on by default; switch it off or change its colour order under *Setup > LED outputs > Board's
RGB LED*, which also has the brightness slider and a colour-order test. It runs from the board's
3.3 V, so it shows with the LED power switch off, and the power limit doesn't dim it (its few mA
are part of the board's current). It needs the PixelDrift LED driver (the S3's only driver since
v1.12.0); if that driver can't start, it stays dark. The setting stays with the board, not in profiles.

### Profiles

A profile is a named copy of every setting except Wi-Fi, the page layout, the power limit, the battery settings, the LED driver and the board's RGB LED, so one board can be
moved between cars or bodies. Up to 8 profiles; they survive a factory reset. Save, load and
delete them on the Setup screen. The welcome page has one-tap buttons for the two used last.

### Body-kit presets

The Lamps screen can replace the lamp list with a starting layout: **JDM drift** (indicators,
sidelights, headlights, brake, reverse, exhaust), **US with side markers** (the same plus amber /
red corner markers) or **Simple** (headlights and brake lights only). Colours, pins and the
receiver are left alone. Save a profile first if you want to keep the old layout.

### Home-screen app

The pages carry a web app manifest and icons, so **Add to Home Screen** gives a PixelDrift icon.

- **iPhone / iPad (Safari)**: opens full screen like an app.
- **Android (Chrome / Samsung Internet)**: the car is plain `http`, so Android adds a shortcut that
  opens in a normal browser tab rather than installing an app. This can't be fixed in firmware. A
  workaround to try: open `chrome://flags/#unsafely-treat-insecure-origin-as-secure`, add
  `http://192.168.4.1`, relaunch Chrome, then use *Install app* (untested; Chrome may need mobile
  data on to finish installing). A web-app wrapper such as Native Alpha (F-Droid) is another option.


## Light Installation tips

  **WIP - installation tips inbound**

## The web page

The settings page (`/settings`) has five screens, chosen from the menu bar (bottom of the screen by
default, or the top: *Setup > This page*).

Every screen has the PixelDrift banner at the top: the logo with the end of the car's Wi-Fi name
after "Drift" in the same blue letters (`PixelDrift-1A2B`, `PixelDrift-Dev1`), the loaded profile's
name under it, and on the right a **Config mode** pill with a **Saved** (green) or **Saving…**
(orange) pill underneath. (From v1.4.0; any 4-character end from v1.5.0.) **Not saved** means the car
couldn't write the change to its memory: it's in use now, but a power-off loses it. The car tries again
every 30 seconds.

### Status

- **Done, back to driving** button.
- **Car view**: the car from above with every lamp, the underglow and the spectator bar in their
  colours right now. Lamps are placed by their type and name, or where you put them on the Lamps
  screen; any that can't be placed sit in a tray below. Tap a lamp to flash it on the car.
- State chips in fixed places, so nothing moves as the car changes state: lights, throttle (idle,
  driving, braking...) and steering on one row, and a line under them for anything else (no receiver
  signal, hazards countdown or flashing, the lamp being flashed).
- **Power**: the estimated current against the limit as a bar, with a line saying whether the power
  limit is dimming the LEDs and by how much. Tap it for **Details**: the board's current and each LED
  output's (as sent, dark LEDs included), so a meter reading can be checked strip by strip and each
  output's *mA per LED* (Setup) adjusted to match.
- **Battery** (boards that measure it): the voltage as a bar from the cut-off to a full cell, with the
  cells and the cut-off under it, "Low" near the cut-off, or the countdown to lights off.
- **Lights on**: lights the car as if the lights switch were on, to check LEDs without a receiver
  (off again at Done).
- **Live RC input** bars, updated about ten times a second.
- **Flash each lamp in strip order**: walks along the strip one lamp at a time, to check wiring
  and counts.

### Lamps

The lamp list in strip order, starting at the controller. Tap a lamp to rename it, change its type,
its Running / Function / Dark colours and its place on the car view (it flashes on the car as you
edit). Add lamps at the end, remove or reorder them, or start from a body-kit preset. Adding or
removing lamps takes effect after a reboot; everything else is live.


### Colours

Hue, saturation and brightness sliders for each colour slot except the underglow's, with **Show on
the car**: while the screen is open the car lights only what uses the colour you are editing. Also
the global **Brightness limit, all LEDs**.

The **Underglow** card (when the underglow has LEDs) sets its colours (Underglow 1, Underglow 2 and
Knob colour: hue and saturation), brightness, brightness limit, effect speed (1 to 10) and, at the
top, the **Underglow mode** used without an underglow switch, with a line saying whether a switch is
picking the effect instead. Its header shows the effect now and where it comes from. **Show this
effect on the car** runs any effect on the underglow, whatever the switch says, while the screen is
open. See [Underglow](#underglow).

### RC

- **Receiver**: type (SBUS, Sanwa SSL, iBUS, PWM) and channel count. Takes effect after a reboot.
- **Centre and deadband**: **Learn the centre at power-up** (on by default; off uses the saved centre, from v1.22.0), and the deadband for throttle and steering, 0 to 30 % of travel.
- **Channel ranges**: live bars for each channel. **Learn ranges from the transmitter**: move every
  stick, trigger, wheel and switch to both ends, then **Save ranges**. Works for SBUS, Sanwa and iBUS
  channels and for the PWM inputs. Let go of the sticks before pressing Save: throttle and steering
  neutral are measured again as the ranges are saved (all receivers from v1.13.7; PWM only before),
  so no reboot is needed. For SBUS, Sanwa and iBUS the centre in use shows under the bars.
- **Switches and knobs** (serial receivers with more than 3 channels, and PWM receivers): for each of
  AUX1 to AUX5 (CH4 to CH8; a PWM receiver's AUX1 and AUX2 are its CH3 and CH4), its job and number of switch positions (2 to 9, evenly spaced):

  | Job | What it does |
  |---|---|
  | Not used | |
  | Lights on / off | First position off, any other on |
  | High beam flash | First position off, any other flashes the high beams |
  | Underglow mode | Each position runs the effect picked for it below the channel (see [Underglow](#underglow)); the position the switch is in is highlighted |
  | Underglow knob | A knob or slider turns the hue of the underglow's Knob colour, or the underglow brightness (picked beside it) |
  | Spectator lights on / off | First position off, any other on |

  Defaults: AUX1 lights, AUX2 high beam, AUX3 underglow mode (9 positions), AUX4 underglow colour
  knob, AUX5 not used. If two channels have the same job, the lower one wins. Below the channels,
  **Underglow without a switch** picks the underglow's effect when no channel is set to Underglow
  mode (the same setting as on the Underglow card). A Sanwa receiver has only AUX1 (CH4), and a
  car with an underglow shows this card even with no aux channels, for that setting.
- With a PWM receiver: live pulse widths in µs for all four inputs and the learned neutral for
  throttle and steering. An aux wire that isn't sending pulses shows "No signal".
- **Reverse channels** (at the bottom): a switch for each channel (SBUS, Sanwa and iBUS: CH1 to the last channel;
  PWM: CH1 to CH4), with live steering and throttle bars for serial receivers. Works
  straight away, no reboot. Saved in `config.json`, profiles and exports.

### Setup

- **Profiles**: save, load, replace and delete (two taps to confirm).
- **LED outputs**: for each output (Car strip RGBW part, Car strip RGB part, Underglow, Spectator
  lights): pin, LED count, chipset (see *Chipsets* below) and colour order (RGB, RBG, GRB, GBR,
  BRG, BGR). **Test the colour order** lights the output red, then green, asks what you saw, works
  out the right order, saves it and confirms with blue. **mA per LED, full white** for the power
  limit (about 55 for WS2812B, 80 for SK6812 RGBW; 0 leaves the output out). Also the **LED power
  switch** pin. Pins, counts and chipsets need a reboot; colour order and mA are live. The **LED
  driver** line shows which driver sends the LED data and how it's doing. On the
  SuperMini, **Board's RGB LED**: show the status LED on it (on by default), its colour order (RGB by default)
  with the same colour-order test, and the status LED brightness. All live.
- **Power limit**: the limit in mA (0 = off), the board's own current with Wi-Fi on, and **Keep the
  car lamps bright**. Kept with the board, not in profiles. All live.
- **Battery** (boards that measure it): the low-battery cut-off on or off, the cells (Auto, 2S, 3S, 4S),
  the cut-off per cell (3.00 to 3.80 V), and **Correct the reading**: type what a meter shows across the
  battery and tap *Correct to this*. Kept with the board, not in profiles. All live.
- **Features**: Turn signals, Underglow, Spectator lights, Hazards when idle (and which lamps flash
  with them), HID-style headlights, Fog lamps (not used yet). All live.
- **Timings**: hazards start after (s), hazard flash (ms), turn signal flash (ms), turbo above (%),
  spectator bar full at (%), spectator turbo flash above (%), spectator flash (ms), lights off when
  idle (s).
- **Wi-Fi**: the end of the network name, password (8 to 63 characters, empty = open), seconds to join
  after power-up. The name is always `PixelDrift-` plus up to 4 letters or numbers that you choose
  (e.g. `PixelDrift-Dev1`); leave it empty for the board's own 4 characters from its MAC address.
  Name and password need a reboot. From v1.5.0: a whole Wi-Fi name kept by older firmware is turned
  into its last part when the car starts (`PixelDrift-Dev1` stays `Dev1`, `MyRCcar` becomes `Ccar`).
- **This page**: menu bar at the top or bottom. Kept with the board, not in profiles.
- **Backup**: **Export settings** downloads `pixeldrift-<profile>.json` (or
  `pixeldrift-config.json`); **Import** loads one back. The Wi-Fi password is never exported.
- **Advanced**: edit `config.json` directly.
- **Hardware** (the controller board, e.g. ESP32-S3 SuperMini) and **Firmware**: the running version
  and build date, and (from v0.9.0) updates over Wi-Fi. From v1.22.0, if the car has restarted on its own
  (brownout, crash, watchdog), how many times and why the last one happened, with **Clear**.
- **Reboot** and **Factory reset** (rebuilds the settings from `main.cpp`'s defaults; profiles are
  kept).

When a change needs a reboot, a banner at the top offers **Reboot now**. Things that need a reboot:
LED pins, LED counts and chipsets, adding or removing lamps, the receiver type or channel count,
and the Wi-Fi name or password. Everything else applies straight away.

### Welcome page

`http://192.168.4.1/` shows the PixelDrift logo, the build version, the GazTech Industries logo at the bottom, up to two **Load and
drive** buttons for the profiles used last, and **Settings**. A profile button loads the profile,
saves, and turns Wi-Fi off; if the profile needs a reboot (different pins, lamps or receiver) the
car restarts into it with Wi-Fi off.

---

## Receivers

All four receiver types are built into every firmware. The RC page picks one (saved in
`config.json`, read at boot).

| | SBUS | Sanwa SSL | iBUS (FlySky) | PWM |
|---|---|---|---|---|
| Channels | 3 to 8 | 4 | 3 to 8 | Up to 4 inputs: CH1 steering, CH2 throttle, CH3 Aux 1, CH4 Aux 2 |
| Wiring | Serial RX pin | Serial RX pin | Serial RX pin (the receiver's iBUS servo port) | CH1 GPIO6, CH2 GPIO5, CH3 GPIO7, CH4 RX pin (GPIO44) |
| Signal | 100000 baud, inverted (handled in firmware, no inverter needed) | 115200 baud, not inverted | 115200 baud, not inverted | 50 Hz servo pulses |
| Aux switches | AUX1..AUX5 = CH4..CH8 | AUX1 = CH4 | AUX1..AUX5 = CH4..CH8 | AUX1 = CH3, AUX2 = CH4 (each only while its wire sends pulses) |
| Lost signal | No good frame for 500 ms (failsafe or lost-frame flag set) | No frame for 500 ms | No frame for 500 ms (iBUS has no failsafe flag) | No throttle pulse for 500 ms |

Channel order for serial receivers: **CH1 steering, CH2 throttle, CH3 gyro** (read, not used yet),
then AUX1 to AUX5.

All four receiver decoders are separate libraries in the GazTech Industries organisation, pulled
in through `lib_deps` (see [Building](#building-the-firmware)):
[SBUS_decoder](https://github.com/GazTech-Industries/SBUS_decoder),
[Sanwa_SSL_Decoder](https://github.com/GazTech-Industries/Sanwa_SSL_Decoder),
[IBUS_Decoder](https://github.com/GazTech-Industries/IBUS_Decoder) and
[RC_PWM_Decoder](https://github.com/GazTech-Industries/RC_PWM_Decoder). `main.cpp` does the
calibration, reverse, signal-loss and filtering on top of them.

**SBUS** uses the `gti::SbusRx` decoder (SBUS_decoder, from v1.5.2; in `main.cpp` before that). Frames are found by the quiet gap the receiver
leaves between them: the serial port hands over everything that arrived once the line has been
quiet for about 0.9 ms, and only a whole 25-byte frame (0x0F first, a valid footer last) counts.
Searching the byte stream for 0x0F instead (as the Bolder Flight library did up to v1.0.0) can lock
onto a 0x0F inside a frame after a few bytes are lost, for example while config.json is saved to
flash, and then reads the same wrong values as good frames: every channel stuck low, steering
hard left. Default ranges are 192 to 1792 (FlySky-style SBUS); learn the real ranges on the RC page.

**Serial throttle and steering neutral** (SBUS and Sanwa from v1.13.7, iBUS from v1.24.0) is learned like a PWM
receiver's: from the first 40 good frames after power-up, and again whenever new ranges are saved
on the RC page. Throttle and steering are measured from that neutral to each calibrated end, so a
transmitter whose sticks don't rest exactly half way between the ends (trim, sub-trim, a 7:3
throttle split) still reads 0 at rest. A reading outside the middle half of the range (a stick
held), or one that moves while it's measured (a thumb on the stick, from v1.22.0), isn't trusted: at
power-up the centre saved from an earlier run is used (the middle of the range if there isn't one),
and on a re-measure the old neutral is kept. Before v1.13.7 the centre was always the middle of the range.
A steady reading within 100 µs of where the receiver type puts a centred stick (992 for SBUS, 1500 µs
for the others) is always trusted, so a brake end point turned right down on the transmitter is fine.

**Restarts mid-drive** (from v1.22.0, all receivers): each trusted throttle and steering centre is
saved in NVS. If the car restarts on its own (a brownout when the battery sags, a crash or a
watchdog), it uses the saved centre straight away instead of measuring it again, because the driver's
thumb is usually still on the throttle. Before v1.22.0 a restart at 20 % throttle made 20 % the new
centre: brake lights at rest and idle lights at 20 % throttle until the next power-up. Restarts like
this are counted across power-ups and shown on the Setup page (Hardware card) with the last one's
reason, so one that happened with Wi-Fi off still shows afterwards.

**Learn the centre at power-up** (RC page, *Centre and deadband* card, `rc.learnCentre`, from v1.22.0,
all receivers, on by default): turn it off and the car no longer measures the throttle and steering
centre at power-up. It uses the centre saved the last time it was measured (the middle of the range,
or 1500 µs for PWM, if none is saved). Saving ranges on the RC page still measures and saves it.
Read at power-up, so a change applies from the next one.

**Sanwa SSL** uses the `gti::SslRx` decoder (Sanwa_SSL_Decoder). Each 10-byte frame ends in a checksum, and the decoder only takes a frame whose checksum and
channel values (500 to 2500 µs) are right, so it doesn't have SBUS's problem: after lost bytes it
drops the broken frame and picks up again at the next header or quiet gap. The frames it drops
show on the RC screen as broken frames skipped (from v1.1.2; before that only SBUS's were counted).
Sanwa ranges can be learned anywhere in 500 to 2500 µs from v1.13.7; before that, ends above
1968 were cut off, which also moved the centre. The default ranges are still SBUS's 192 to 1792,
so learn the ranges after switching a car to Sanwa.

**iBUS** (FlySky, from v1.24.0) uses the `gti::IbusRx` decoder (IBUS_Decoder). It has both guards:
frames are found by the quiet gap between them, like SBUS (the receiver sends a 32-byte frame
about every 7 ms), and a frame only counts if it starts 0x20 0x40 and its checksum is right, like
Sanwa. Lost or garbled bytes cost one frame, which shows on the RC screen as a broken frame
skipped. Channels are in microseconds (1000 to 2000 at normal travel, learnable anywhere in 500 to
2500). Ranges that don't fit iBUS (such as SBUS's 192 to 1792 after switching a car over) are
replaced by 1000 to 2000; learn the real ranges on the RC page. Use the receiver's iBUS servo
port, not the sensor port. iBUS has no failsafe flag, so set failsafe on the transmitter (throttle
at neutral): a receiver that stops sending when it loses the transmitter shows as signal lost, but
one that sends failsafe positions looks like live sticks.

**PWM** inputs are measured by `gti::PwmRx` (RC_PWM_Decoder, from v1.5.2; `src/rc_pwm.cpp` before
that), timed in hardware with the ESP32-S3's MCPWM capture unit, so Wi-Fi and LED
updates don't make the readings jitter. Each reading is the
median of the last three pulses. Throttle and steering **neutral is learned in the first half
second** after the receiver starts (within 100 µs of 1500 µs, otherwise 1500 is used), so leave the
sticks centred while the car powers up. It is measured again (the same way, but keeping the old
neutral if a stick is held) whenever new PWM ranges are saved on the RC page. The ends default to 1000 / 2000 µs; learn them on the RC
page. While a PWM receiver is selected, GPIO 5, 6 and 7 can't be used for LEDs, and the page moves
any LED output off them.

From v1.11.0 a PWM receiver has **up to four wires**. Throttle (GPIO5), steering (GPIO6) and Aux 1
(GPIO7, the old "aux" input) stay where the 3-wire setup had them, and Aux 2 uses the RX pin
(GPIO44), which a PWM receiver doesn't otherwise need. Aux 1 and Aux 2 are AUX1 and AUX2 on the RC
screen: the same jobs, switch positions, ranges and reverse switches as an SBUS receiver's AUX1 and
AUX2 (CH4 / CH5), so a profile keeps its aux jobs when the receiver type changes. An aux wire counts
only while its pulses keep coming (as for the throttle, 500 ms), so a car with only steering and
throttle wired works as before; while the throttle signal is lost the aux switches keep their last
positions. `rc.pwmCal` holds four ranges, in the order throttle, steering, aux 1, aux 2 (a
`config.json` from before v1.11.0 has the first three and loads unchanged). The S3 times all four
with MCPWM capture (three in group 0, the fourth in group 1); that hardware is separate from the RMT
peripheral the LED outputs use, so the two don't share anything.

On the **PixelDrift PCB** (`pixeldrift_rev-1_0` build, from v1.17.0) a PWM receiver has **two
wires**: throttle on RX1 (J18 pin 2, GPIO44), always, and a second wire on RX2 (J18 pin 3, GPIO1). The RC
page's "Second wire" list makes that wire steering (the default) or Aux 1, saved as `rc.pwmWire2` (`"steering"` or
`"aux1"`) and applied straight away, no reboot. With Aux 1 the car has no steering input (it reads
straight, so no turn signals from steering); with steering there's no aux switch, so the lights follow
the throttle. The wire that changes job starts afresh: steering learns its neutral from its first
pulses again. `rc.pwmCal` keeps its four ranges; only the two in use are learned. Other builds keep
all four wires and ignore `rc.pwmWire2`.

---

## Hardware and wiring

### Boards

| Board | PlatformIO env | Status |
|---|---|---|
| ESP32-S3 SuperMini | `esp32s3_supermini` | A bare SuperMini, wired by hand. Board file in `boards/` |
| PixelDrift PCB rev 1.0 | `pixeldrift_rev-1_0` | A SuperMini on the PixelDrift carrier board (see [below](#pixeldrift-pcb-rev-10)) |

Both use the same 4 MB partition table with two OTA app slots (`partitions_4MB_ota.csv`, also used
on 8 MB boards):

| Partition | Offset | Size | Holds |
|---|---|---|---|
| nvs | 0x9000 | 20 KB | Preferences (OTA notes) |
| otadata | 0xE000 | 8 KB | Which app slot boots |
| app0 | 0x10000 | 1.75 MB | Firmware |
| app1 | 0x1D0000 | 1.75 MB | Firmware (the other OTA slot) |
| spiffs (LittleFS) | 0x390000 | 384 KB | `config.json`, profiles |
| coredump | 0x3F0000 | 64 KB | |

### Default pins

These are the factory defaults. Each LED output and the LED power switch can be moved to any pin in
the board's list from *Setup > LED outputs*.

**ESP32-S3 SuperMini:**

| Function | Pin |
|---|---|
| Car strip, RGB part | GPIO1 |
| Underglow | GPIO2 |
| Car strip, RGBW part | GPIO3 |
| LED power switch | GPIO4 |
| Spectator lights | GPIO8 |
| SBUS / Sanwa / iBUS receiver | RX (GPIO44) |
| PWM throttle / steering / aux 1 | GPIO 5 / 6 / 7 |
| PWM aux 2 | RX (GPIO44) |

LED pins the page offers on the SuperMini: GPIO1 to GPIO13 (GPIO43 /
44 are the receiver's serial port and GPIO48 is the on-board RGB LED, which can show the status
LED: see *Status LED*).

**PixelDrift PCB rev 1.0** (env `pixeldrift_rev-1_0`, a SuperMini on the carrier board, see
[PixelDrift PCB rev 1.0](#pixeldrift-pcb-rev-10)): the four LED
outputs go through the board's 5 V buffer to the 8-pin LED socket J17, so the page offers only those
four pins, named after their J17 pin and the label on the back of the board. Swap outputs between them
if the wiring needs it. There's no LED power switch on this board. SBUS and Sanwa receivers go on RX1
(J18 pin 2, GPIO44), with their ground on J18 pin 1.

| Function | Pin |
|---|---|
| Car strip, RGB part | J17 pin 3, RGB (GPIO2) |
| Car strip, RGBW part | J17 pin 4, RGBW (GPIO3) |
| Spectator lights | J17 pin 5, SPEC (GPIO4) |
| Underglow | J17 pin 8, UG (GPIO5) |

### LED outputs

There are four outputs:

- **Car strip**: one chain of lamps, split across two pins. The first *N* lamps in the list are on
  the **RGBW** output (e.g. SK6812 RGBW), the rest on the **RGB** output (WS2812B). Set *N* with the
  RGBW part's LED count; the RGB part is the rest. With no RGBW LEDs, set it to 0.
- **Underglow**: its own strip, up to 60 LEDs, even count.
- **Spectator lights**: its own strip, up to 20 LEDs.

Chipsets (single data wire, picked per output on the Setup page):

| Chipset | Notes | Driven with the timing of |
|---|---|---|
| WS2812B, WS2812 | the usual 5 V strips | WS2812 |
| WS2813, WS2815 | backup data line; WS2815 is 12 V | WS2812 (as WLED does) |
| SK6812 | RGB or RGBW | SK6812 |
| WS2814 | RGBW, 12 / 24 V: use it on the RGBW output | WS2814 |
| SM16703 | | SK6812 (same timing in FastLED) |
| WS2811 | usually 12 V, one chip per 3 LEDs | WS2811 800 kHz |
| WS2811_400 | a WS2811 strapped for 400 kHz | WS2811 400 kHz |
| APA106, PL9823 | 5 mm / 8 mm through-hole LEDs | APA106 |
| APA104 | the 5050 size. For the tiny APA104-1515 and APA104-1010, pick SK6812: their timing is different | APA106 |

Whether an output is RGB or RGBW comes from the output (the RGBW part of the car strip), not the
chipset. Two-wire chips with a clock line (APA102, WS2801, ...) aren't supported. The colour order
is applied in software, so a strip with the wrong order can be fixed live with *Test the colour
order*.

List every LED on the strip as a lamp, including spare ones after the last lamp (as *Other*, all
off). The controller only sends data for the LEDs it knows about, so an LED past the end of the
list never gets set and may flicker or copy its neighbours.

### PixelDrift PCB rev 1.0

The PixelDrift carrier board (23.9 x 40.68 mm, 4 layers) takes the car's LiPo, makes 5 V for the
LEDs and the SuperMini, buffers the receiver and LED signals, and measures the battery. JLCPCB
assembles the board; the SuperMini and the wires are fitted by hand. Flash it with the
**PixelDrift PCB rev 1.0** build (env `pixeldrift_rev-1_0`).

#### What you need

| Part | Notes |
|---|---|
| PixelDrift PCB rev 1.0 | Assembled by JLCPCB (all the parts on the top) |
| ESP32-S3 SuperMini | Soldered flat on the top of the board by its 18 edge pins, USB end flush with the board edge |
| Thermal pad, 0.5 mm silicone, about 12 x 16 mm | Between the SuperMini and the board. Keep it off the antenna end |
| Battery lead, about 20 AWG, with a plug for your pack | Soldered to the battery pads (J6). The + pad has a + in a box on the silkscreen |
| JST-GH 8-pin lead (housing GHR-08V-S) | For the LED socket J17 |
| JST-GH 3-pin lead (housing GHR-03V-S) | For the receiver socket J18, to a servo plug or your receiver's serial port |
| 5 V addressable LEDs | WS2812B, SK6812 and the others in [LED outputs](#led-outputs) |
| Underglow splitter (optional) | A small separate board that feeds two underglow strips from J17's underglow pins: two JST-GH 4-pin sockets (leads: GHR-04V-S) and three wire pads for the lead from J17 |
| Heat-shrink, or a 3D-printed case | Either side of the board can sit on the chassis |

#### Connectors

| Connector | Pin | Signal |
|---|---|---|
| J6, battery pads | + | Battery +, 2S to 4S LiPo (6.0 to 16.8 V), through a 5 A fuse |
| | - | Battery - |
| J17, LEDs (JST-GH 8-pin) | 1 | +5 V |
| | 2 | GND |
| | 3 | Car strip, RGB part (GPIO2) |
| | 4 | Car strip, RGBW part (GPIO3) |
| | 5 | Spectator lights (GPIO4) |
| | 6 | +5 V |
| | 7 | GND |
| | 8 | Underglow (GPIO5) |
| J18, receiver (JST-GH 3-pin) | 1 | GND |
| | 2 | RX1 / PWM1 (GPIO44): SBUS, Sanwa SSL, or PWM throttle |
| | 3 | PWM2 (GPIO1): PWM steering or Aux 1 |

Pin 1 of J17 is the end nearer J18, and pin 3 of J18 is the end nearer J17. The pin labels are on
the back of the board.

#### Things to know

- **Power**: the board's 5 V regulator gives up to **2 A** for the LEDs and the SuperMini together,
  so the LED power limit (2000 mA by default) is what keeps it there. J17 has two +5 V and two GND
  pins because each JST-GH pin carries 1 A. The splitter's two strips share the one underglow feed
  (1 A).
- **No reverse-polarity protection**: a battery connected backwards blows the fuse and can damage
  the board. Check the + pad before you plug in.
- **USB doesn't light the LEDs**: on USB alone the SuperMini runs and serves the page, but the LEDs
  get no power until the battery is connected.
- **The receiver isn't powered from J18**: J18 carries ground and the signals only. The receiver
  stays powered from the ESC, as usual. The inputs are buffered and take 3.3 V or 5 V signals.
- **LED data** is buffered up to 5 V, so 5 V strips get a clean signal on long runs.
- **Battery monitor**: the board measures the pack on GPIO9 and turns the lights off below the
  cut-off (see [Low-battery cutoff](#low-battery-cutoff-pixeldrift-carrier-board)).
- **There's no LED power switch**, so the strips' idle current (about 1 mA an LED) is drawn whenever
  the battery is connected.

### Notes

- **Logic levels**: the ESP32 is a 3.3 V part. Most WS2812-type strips take 3.3 V data at short
  distances; a 74HCT-type level shifter helps on long runs. Check that a receiver's signal isn't
  above 3.3 V. (The PixelDrift PCB has both buffers built in.)
- **Power** (bare SuperMini): power the LEDs from the car's 5 V supply, not the board. The LED power switch pin can
  drive a MOSFET so the LEDs draw nothing while the lights are off.
- **Wi-Fi power**: the access point transmits at 8.5 dBm. Many SuperMini boards can't hold a
  connection at full power (small antenna and regulator).
- **LED data and Wi-Fi**: on the ESP32-S3 the LEDs are sent by PixelDrift's own RMT driver
  (`src/led_rmt.cpp`): bigger buffers and a flash-safe interrupt, so Wi-Fi and settings saves can't
  push a colour onto the wrong LED. *Setup > LED outputs* shows its frame counters. FastLED's own
  driver is only used on other chips (since 1.12.0 it's left out of S3 builds, saving about 95 KB).
- **Flicker on one LED** is almost always wiring: a flickering first LED on Garf's car was a bad
  joint. Reflow the joints and check the data line before suspecting the firmware.

---

## Building the firmware

### On GitHub (no setup needed)

`.github/workflows/build-firmware.yml` builds every board on GitHub Actions:

- on every pull request (one check per board),
- on pushes to `main` and `dev-*` branches (merges into the dev branch keep its build caches warm),
- by hand from the Actions tab (*Run workflow*).

Each run's **Artifacts** (Actions tab, or the PR's checks > Details > Summary) hold a zip per board
with `firmware.bin`, `firmware-factory.bin`, `bootloader.bin`, `partitions.bin` and `boot_app0.bin`,
kept for 30 days.

After a push to `main` where every board built, a bot commit puts
the new files into the repository's **`firmware/`** folder:

```
firmware/<board>/pixeldrift-<board>-v<version>.bin          app only (update over Wi-Fi)
firmware/<board>/pixeldrift-<board>-v<version>-factory.bin  full image (flash at 0x0)
firmware/README.md, firmware/VERSION
```

Older builds stay in that folder's git history. Don't edit `firmware/` by hand, and pull before
pushing to `main` (the bot commit lands a few minutes after a merge). A change that only touches
`firmware/` or Markdown files doesn't start a build.

### Locally with PlatformIO

1. Install [PlatformIO](https://platformio.org/) (VS Code extension or `pip install platformio`).
2. The receiver libraries (SBUS, Sanwa SSL, iBUS, RC PWM) are fetched from GitHub by `lib_deps` on the
   first build, so there's nothing to clone. They are pinned to a release tag
   (such as `#v1.0.1`); to take a new library version, change the tag. To work on a library and the
   firmware together, swap its `lib_deps` line for the path of your local clone (keep that change
   out of commits).
3. Build and upload from the repository root:

   ```sh
   pio run -e esp32s3_supermini                       # build
   pio run -e esp32s3_supermini -t upload             # build and flash over USB
   pio device monitor -b 115200                       # serial log
   ```

   Use `pixeldrift_rev-1_0` for the PixelDrift PCB. On Windows, if
   esptool's progress output crashes the upload, set `PYTHONIOENCODING=utf-8`.

The platform is [pioarduino](https://github.com/pioarduino/platform-espressif32), pinned to release
`61.04.00` (Arduino core 4.0.0 on ESP-IDF 6.1). `custom_sdkconfig` in `platformio.ini` turns off
Wi-Fi and network features the car doesn't use (WPA3 and other WPA supplicant extras, IPv6, PPP,
Bluetooth, mDNS) to save flash, so PlatformIO rebuilds the framework libraries: the **first build
takes about 15 minutes** and downloads ESP-IDF, and later builds are normal speed. CI caches the
rebuilt framework per board, so only a run after a change to those settings (or the platform pin)
rebuilds it; the run's Summary says which. Logging and
assert messages are unchanged. Libraries: ArduinoJson 7, ESPAsyncWebServer 3, FastLED 3.10, and the GazTech SBUS, Sanwa SSL, iBUS and RC PWM decoders.

Two pre-build scripts run every build:

- `tools/embed_ui.py` gzips `ui/index.html`, `ui/welcome.html`, the manifest and icons into
  `include/ui_*.h` (generated, git-ignored). Edit the pages in `ui/`, not the headers.
- `tools/build_date.py` writes today's date into `include/build_date.h` for the "Build Ver" line.

---

## Installing and updating firmware

### From your browser (easiest)

Open the **[PixelDrift install page](https://gaztech-industries.github.io/PixelDrift/)** in Chrome
or Edge on a computer, pick your board, plug it in over USB and press **Install**. It installs the
latest release's full image (bootloader, partitions and app). Leave **Erase device** unticked to
keep the car's settings and profiles. If the board doesn't show up, put it in download mode (hold
**BOOT**, press **RESET**). Then join the car's Wi-Fi and open http://192.168.4.1.

**Pick the right board.** The SuperMini and PixelDrift PCB builds both run on an ESP32-S3, so the
installer can't tell them apart and installs whichever you pick. Wi-Fi updates only accept
firmware for the board the car is running, so moving a car from one board's build to another
(e.g. SuperMini to PCB) takes one USB install from this page.

Every release's files are also on the repository's
[Releases](https://github.com/GazTech-Industries/PixelDrift/releases) page.

### Which file?

| File | What it is | Use it for |
|---|---|---|
| `firmware-factory.bin` (`...-factory.bin` in `firmware/`) | Bootloader, partition table, OTA selector and app in one | First install over USB, at **0x0** |
| `firmware.bin` (`...-v<version>.bin` in `firmware/`) | The app only | Updates over Wi-Fi |

Pick the file for your board: the Wi-Fi updater refuses firmware built for the other board (SuperMini
or PixelDrift PCB).
Released versions are on the [Releases](https://github.com/GazTech-Industries/PixelDrift/releases)
page (`pixeldrift-<board>-v<version>-factory.bin` and `pixeldrift-<board>-v<version>.bin`). The
latest build of `main`, released or not, is in the repository's [`firmware/`](firmware/) folder.

### Over USB

Put the board in download mode if it doesn't connect: hold **BOOT**, press and release **RESET**
(or plug in USB while holding BOOT), then let go.

**In a browser** (Chrome or Edge on a computer): open
[ESP Tool (esptool-js)](https://espressif.github.io/esptool-js/), **Connect**, choose the board's
port, add `firmware-factory.bin` at address **0x0**, **Program**. Press RESET afterwards.

**With esptool**:

```sh
esptool --chip esp32s3 write-flash 0x0 pixeldrift-esp32s3_supermini-v1.20.2-factory.bin
# app only, keeping the NVS area too. The first line makes the car start the slot you write; without it,
# a car that was updated over Wi-Fi can go on running the firmware in its other slot:
esptool --chip esp32s3 erase-region 0xe000 0x2000
esptool --chip esp32s3 write-flash 0x10000 pixeldrift-esp32s3_supermini-v1.20.2.bin
```

(Older esptool versions spell them `esptool.py ... write_flash` and `erase_region`.)

**With PlatformIO**: `pio run -e <board> -t upload` writes all the parts.

The full image rewrites everything from 0x0 to the end of the app, which also clears the NVS area
(OTA notes). `config.json` and profiles are in the LittleFS area past it and are
kept.

### Over Wi-Fi (OTA), from v0.9.0

> Firmware before 1.0.0 can't install PixelDrift firmware over Wi-Fi (it has no updater, or looks
> for the old firmware tag), so the first install of 1.0.0 or later has to be over USB. After that,
> updates can go over Wi-Fi.
>
> **Cars on 1.0.0 to 1.4.0:** the Setup page in those versions refuses every file with "That file
> isn't PixelDrift firmware." (its check looked for the old tag). The car itself checks the file
> correctly, so send it with `tools/ota_upload.py` from a laptop joined to the car's Wi-Fi instead
> of the page (no USB needed):
>
> ```
> python tools/ota_upload.py firmware/esp32s3_supermini/pixeldrift-esp32s3_supermini-v1.4.1.bin
> ```
>
> It makes the same checks as the page, sends the file, and the car reboots into it. From 1.4.1 the
> page works again.

1. Download `firmware.bin` for the board (a run's Artifacts, or `firmware/<board>/` in the repo).
2. Join the car's Wi-Fi and open *Settings > Setup > Firmware*.
3. **Choose firmware.bin...**. The page checks the file before sending it: it must be an ESP32 app
   image, carry the PixelDrift firmware tag for **this board**, and fit the app slot. A
   `firmware-factory.bin` is refused (it's for USB).
4. **Install x.y.z**. A progress bar shows the upload (about a minute). The car writes it into the
   other app slot while the lights keep running, checks it, then reboots into it. Rejoin the Wi-Fi
   to carry on: the page reloads by itself once the car has restarted, and (from v0.9.1) says
   whether the update worked, or failed and the car went back to the old firmware, in a popup
   you close with its button (from v0.9.2). The welcome page shows it too, if that's what opens.

If the file is wrong or the upload stops, the car keeps the firmware it had. If the bootloader has
rollback enabled (it does in current builds), new firmware has to run for 5 seconds before it is
kept; firmware that crashes at boot is swapped back automatically and the page says so. **Go back
to x.y.z** (two taps) switches to the previous firmware in the other slot by hand.

Every build carries a tag `PDFW1:<board>;<version>;` (`FIRMWARE_TAG` in `main.cpp`) with the board
name `esp32s3_supermini` or `pixeldrift_rev-1_0`. Renaming those breaks Wi-Fi updates
between builds, and so does changing the `PDFW1` prefix.

---

## DIY Hardware

### WIP - To follow

---

## Version numbers

The firmware version is `MAJOR.MINOR.FIX`, set in one place near the top of `src/main.cpp`:

```cpp
#define VERSION_MAJOR 0
#define VERSION_MINOR 8
#define VERSION_FIX 1
```

The car shows it as **Build Ver 0.8.1 26.11.2026** (version, then the build date as DD.MM.YYYY) on
the welcome page and the Setup screen, prints it on the serial log at boot, and sends it in
`GET /api/status` as `version` and `buildDate`. The date is filled in at build time.

Every PR bumps the version once, from its base branch:

| The PR... | Bump |
|---|---|
| fixes a bug, makes a small tweak, or changes only docs | FIX (0.8.0 to 0.8.1) |
| adds a feature, setting, page or API call | MINOR, FIX to 0 (0.8.1 to 0.9.0) |
| breaks something, e.g. old `config.json` or profiles no longer load | MAJOR, the rest to 0 |

See [`CONTRIBUTING.md`](CONTRIBUTING.md) for the full rule.

---

## Settings file and API

Settings live in **`/config.json`** on the LittleFS partition. On first boot, or after a factory
reset, it is built from the defaults in `main.cpp`'s *USER CONFIGURABLE AREA*. A file that can't
be read is renamed `/config.bad.json` and replaced with the defaults. Profiles are
`/profile1.json` to `/profile8.json`.

Top-level keys: `ledPowerPin`, `maxBrightness`, `underglowMaxBrightness`, `outputs`
(`carRgb`, `underglow`, `carRgbw`, `spectator`: `pin`, `chip`, `order`, `count`), `colours`
(`[h, s, v]` per slot), `lamps` (`name`, `type`, `run`, `fn`, `dark`, optional `pos`), `features`,
`timings`, `rc` (`protocol`, `channels`, `cal`, `pwmCal`, `pwmWire2`, `deadband`, `learnCentre`, `reverse`, `aux`), `underglow`
(`switch`: the effect for positions 1 to 9, `noSwitch`, `brightness`, `speed`, `knob`: `hue` or `brightness`), `wifi` (`suffix`,
`password`, `apWindowS`; an older `ssid` is read once and turned into `suffix`), `page` (`menu`), `power`,
`battery` (`cutoff`, `cells`, `cellCutoffMv`, `cal`; kept with the board), `statusLed` (`brightness`), `onboardLed` (`status`, `order`; kept with the board), `ledDriver` and `profile`. The *Advanced* card shows the whole file.

The page talks to the car over a small JSON API (documented at the top of `src/web.cpp`):

| Call | What it does |
|---|---|
| `GET /api/config`, `POST /api/config` | Read / change settings (any part; missing keys keep their value). Replies say whether a reboot is needed |
| `GET /config.json` | Export as a download |
| `GET /api/status`, `GET /api/live` | Version, Wi-Fi and live readings; `/api/live` streams them ~10 times a second (server-sent events) |
| `GET /api/board` | The board's LED pins, names and limits |
| `GET /api/profiles`, `POST /api/profiles` | List; `{"save"}`, `{"load"}`, `{"delete"}` a profile |
| `POST /api/drive` | Load a profile (optional), save, Wi-Fi off |
| `POST /api/preview` | Lights-on preview, colour preview, colour-order test, underglow effect preview |
| `POST /api/identify` | Flash one lamp, or each lamp in turn |
| `POST /api/exit`, `/api/reboot`, `/api/reset` | Done, reboot, factory reset |
| `POST /api/restarts` | Clear the count of restarts the car didn't ask for (`unexpectedRestarts` in `/api/status`, v1.22.0+) |
| `GET /api/update`, `POST /api/update`, `POST /api/rollback` | Firmware update over Wi-Fi (v0.9.0+) |

Done, reboot, factory reset and the firmware calls only work from the car's own page or from a tool such
as `curl`: a request sent by a page from another web site gets a 403.

---

## Developer switches in main.cpp

The *USER CONFIGURABLE AREA* at the top of `src/main.cpp` sets the **factory defaults**: the lamp
list (`CAR_LAMPS`), colours, timings, chipsets and colour orders, the default receiver (`SBUS`,
`SANWA` or `RC_PWM`) and channel count, and the feature defaults (`TURNSIGNALS`, `FOGLAMPS`,
`NEONS`, `SPEC_LIGHTS`, `HAZARDS`, `HEADLIGHT_HID`). They are copied into `config.json` on first
boot and after a factory reset. After that the web page is the place to change things.

Other switches there:

| Define | Effect |
|---|---|
| `CONFIG_FROM_SOURCE` | Rebuild `config.json` from `main.cpp` at every boot. Page changes then last only until power-off |
| `LED_SET_COLOR_ORDER` | LED test: cycles red, green, blue to check colour order. No receiver code is built |
| `LED_SET_COLORS` | LED test: cycles the light modes to tune colours. No receiver code is built |
| `RC_INPUT_TEST` | Prints receiver readings on the serial log; lights don't run |
| `DEBUG_PRINT` | Extra serial logging (states, channels, fades) |

The serial log runs at 115200 baud over the board's USB port.

---

## Troubleshooting

| Problem | Try |
|---|---|
| Can't see the car's Wi-Fi | Look for PixelDrift-XXXX. Join within the window (2 min by default) after power-up; press BOOT on the board (or power-cycle) to reopen it. |
| Phone joins but the page won't load | Go to http://192.168.4.1 (not https). Accept "stay connected without internet"; turn mobile data off briefly |
| Laptop loses web pages while on the car's Wi-Fi as well as its own | Firmware 1.12.2 or later fixes this (the car's DNS only answers its own names). After updating, run `ipconfig /flushdns` once to clear names Windows cached as 192.168.4.1 |
| Page stalls on a phone | `tools/web_check.py` (from a laptop on the car's Wi-Fi) times the car's replies. If it runs clean, the issue is the phone's connection |
| Colours wrong on a strip | *Setup > LED outputs > Test the colour order* |
| Lamps beyond a point copy others or flicker | The lamp list is shorter than the strip: add spare *Other* lamps up to the real LED count |
| Lamp count or pin change did nothing | Reboot (banner at the top) |
| Brake, reverse or hazards misbehave with the sticks centred | Raise the throttle deadband; learn the channel ranges |
| Turn signals on the wrong side, or steering / throttle / a switch backwards | *RC > Reverse channels*: reverse that channel |
| Throttle or steering off-centre at power-up | Leave the sticks centred for the first half second after power-up. Saving learned ranges on the RC page measures the centre again |
| Throttle centre moved mid-run (brake lights at rest, idle lights part-way up the throttle) | The car probably restarted on its own while driving: see *Setup > Hardware* for the count and reason. From v1.22.0 the centre is kept through such a restart. A brownout points at the supply (battery sag, BEC, wiring) |
| "No receiver signal" | Check the receiver type and wiring (serial RX pin or GPIO 5/6/7) and that the transmitter is bound. The line under it on the RC screen says whether anything arrives on the RX pin |
| RC readings stuck low, no "No receiver signal" | Firmware before v1.0.1 could lock onto the wrong byte of the SBUS stream after a settings save (see [SBUS](#receivers)); reboot, and update. On v1.0.1, check the line under the receiver type on the RC screen and the receiver's failsafe setting |
| Android won't install the app | See [Home-screen app](#home-screen-app) |
| Wi-Fi update refused | Use `firmware.bin` (not `-factory`) built for the same board |
| "That file isn't PixelDrift firmware." with the right file | The car is on 1.0.0 to 1.4.0, whose page check is broken: use `tools/ota_upload.py` (see [Over Wi-Fi](#over-wi-fi-ota-from-v090)) |

---

## Project layout

```
platformio.ini              boards, libraries, build flags
partitions_4MB_ota.csv      two OTA app slots + LittleFS
boards/                     ESP32-S3 SuperMini board definition
src/main.cpp                lights logic, receiver handling, factory defaults (USER CONFIGURABLE AREA)
src/config.cpp/.h           config.json, validation, profiles
src/web.cpp/.h              Wi-Fi access point, web server and API
src/ota.cpp/.h              firmware updates over Wi-Fi (v0.9.0+)
src/boot_info.cpp/.h        why the car started, unexpected-restart count, saved throttle/steering centre
ui/                         index.html (settings), welcome.html, manifest and icons
tools/embed_ui.py           gzips ui/ into include/ui_*.h at build time
tools/build_date.py         build date for "Build Ver"
tools/web_check.py          laptop soak test of the car's web server
tools/ota_upload.py         send firmware.bin to a car over Wi-Fi from a laptop
docs/images/                logo for this README
.github/workflows/          GitHub Actions: build, firmware/ publishing, releases, install page
installer/                  the browser install page (GitHub Pages) and boards.json
firmware/                   latest built .bin files per board (written by CI)
CONTRIBUTING.md             versioning and CI notes
```

---

## History

PixelDrift started as a mash up of some addressable LED code found online. 
It has been deployed on an ESP32 on car for a couple of years, working well, but needed to be re-coded to 
update any of the settings. 
I have used Claude to help me build a self hosted webpage to be able to change the settings in real time, 
from your phone. This makes it acessible to all to use.  

---

## Licence

PixelDrift is free software under the [GNU General Public License v3.0](LICENSE): you can use,
change and share it, and if you share a changed version you share its source under the GPL too.
The PixelDrift name and logo are not covered by the code licence.
