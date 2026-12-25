![Forest Friends: a deer, squirrel, rabbit, dove, raven, bluebird, goat and magpie in a meadow](images/hero.png)

# Forest Friends

A living meadow for the LOLIN S3 Mini Pro. Eight kinds of animal wander, forage, nap and daydream on a screen the size of a stamp, while days pass and weather blows through. There's nothing to win and nothing to set up. You just keep it on your desk.

### [Open the installer](https://nrico.github.io/forest-friends/)

It puts Forest Friends on your board from Chrome or Edge on a computer.

![Six moments on the board: a deer by the lake, a squirrel with a nut, a butterfly, everyone together, goats in the rain, a deer asleep at night](images/screens.webp)

The world is much wider than the screen: a meadow, two lakes, rocks, flowers, logs and trees. A camera follows one story at a time. It might be a rabbit, a ladybug a bird is hunting, or a nut. Now and then everyone gathers in one place.

## The board

![The board with its three buttons, light and screen labelled](images/board.png)

There's nothing to wire. The maker has a page with [specs and pins](https://www.wemos.cc/en/latest/s3/s3_mini_pro.html), a [schematic](https://www.wemos.cc/en/latest/_static/files/sch_s3_mini_pro_v1.0.0.pdf) and [dimensions](https://www.wemos.cc/en/latest/_static/files/dim_s3_mini_pro_v1.0.0.pdf).

**Where to buy it:** [LOLIN on AliExpress](https://www.aliexpress.com/item/3256807173247391.html) (the maker's own "Buy it" link), [Bits4Bots on Tindie](https://www.tindie.com/products/bits4bots/s3-mini-pro-v100-lolin-wifi-bluetooth-iot/) or [HiTechChain](https://hitechchain.se/en/startsida/s3-mini-pro-v100-lolin-wifi-bluetooth-iot-board-based-esp32-s3fh4r2-tft-imu) in Sweden.

## Put it on your board

![Three steps: plug in and install, choose the board, watch the animals or press a button when a test card is clean](images/steps.png)

1. Plug the board in with a USB-C cable that carries data. [Open the installer](https://nrico.github.io/forest-friends/) and press **Install**.
2. Choose **USB JTAG/serial debug unit** in the browser's list and press **Connect**. The install takes about a minute.
3. Watch the animals arrive. If the board shows a test card first, press any button on it while the card has **no red edge**.

These boards are sold with more than one kind of screen, and they look alike. The kind Forest Friends was made on is recognized by itself. On any other you get test cards, and the wrong ones are black, scrambled or have a thin red edge. The board remembers your choice. To choose again, hold the right button for five seconds. Only the first kind has been tried on a real board, so if none of the cards looks right, please open an issue.

Installing replaces whatever is on the board now. The page checks that it's the right kind of board first, and asks before replacing anything it doesn't recognize.

| If this happens | Do this |
|---|---|
| The board isn't in the list | Try another cable. Then unplug the board, hold the **left button** while you plug it back in, let go and press Install again. |
| "Another program is using the board" | Close any serial monitor or other tab that's connected to it. |
| The install stopped partway | Press Try again. An unfinished install can't harm the board. |
| No card and no animals | Unplug the board and plug it back in. |

## Hear the meadow

The board has no speaker, so your phone or computer plays the sound. Birdsong, wind, rain and night insects follow what's on the screen.

- **Over Wi-Fi:** join the network called **Forest Friends**. A page should open by itself. If it doesn't, go to `http://192.168.4.1`. The network has no password and no internet, and anyone nearby can join it to listen.
- **Over Bluetooth:** open the [sound player](https://nrico.github.io/forest-friends/listen/) in Chrome or Edge on a computer, or Chrome on Android, and press **Connect & listen**. It also plays without a board.

## Build it yourself

With [PlatformIO](https://platformio.org/install/cli) and the board plugged in:

```bash
pio run -t upload
```

| Folder | What's in it |
|---|---|
| `src/` | The firmware. `meadow.cpp` is the world, the animals and the camera |
| `portal/` | The page the board serves over Wi-Fi. Run `tools/generate_portal.py` after changing it |
| `player/` | The online sound player |
| `host/` | Runs the meadow on a Mac and saves frames, to try changes without a board |
| `installer/` | The installer page's source. `python3 installer/build.py --compile` rebuilds `docs/` |
| `docs/` | The finished pages, served by GitHub Pages |

<details>
<summary>Commands over USB</summary>

Open a serial monitor at 115200 and type any of these:

| Command | What it does |
|---|---|
| `next`, `world`, `scan`, `crowd`, `gather`, `site` | Choose the kind of story |
| `animal goat`, `bug`, `butterfly`, `nut`, `bush` | Follow something |
| `clear`, `cloudy`, `wind`, `rain`, `storm` | Change the weather |
| `dawn`, `day`, `dusk`, `night` | Change the time |
| `panel choose` | Pick the screen again |
| `rotate upright`, `rotate right`, `rotate flip` | Correct which way is up |

</details>

It draws at about 30 frames a second. The animals are jointed puppets, posed and drawn fresh for every frame.

## License

The code is under the [MIT license](LICENSE). The animal artwork isn't covered by it, so please ask before using the drawings somewhere else. Other people's open-source work is listed in [THIRD-PARTY.md](THIRD-PARTY.md). This is a hobby project and isn't connected with WEMOS or LOLIN.
