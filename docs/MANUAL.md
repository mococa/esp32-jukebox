# Jukebox user manual

Drop a card on the top and a story plays. This manual is for using the jukebox: setting it up, adding stories and
what the button, knob and light do. (Building one? See the [README](../README.md). The project is open source:
<https://github.com/mococa/esp32-jukebox>.)

- [The basics](#the-basics)
- [Getting started](#getting-started)
- [Adding stories](#adding-stories)
- [Playing](#playing)
- [The button](#the-button)
- [The volume knob](#the-volume-knob)
- [The light](#the-light)
- [Connecting to Wi-Fi](#connecting-to-wi-fi)
- [Using it without Wi-Fi](#using-it-without-wi-fi)
- [Troubleshooting](#troubleshooting)
- [Good to know](#good-to-know)
- [Open source](#open-source)

## The basics

Every card has its own number. Each number has one story. Put a card on the slope and the jukebox looks for that
card's story:

1. **Is it on the jukebox's memory card (microSD)?** It plays straight away. No internet needed.
2. **Not there yet?** If the jukebox is on Wi-Fi it downloads the story from your online story library, keeps a copy on
   its memory card, then plays it. Next time it plays instantly from the memory card.
3. **Not there and no Wi-Fi?** The light blinks red for a few seconds and nothing plays.

There is no app, no account and no power switch. To turn it off, unplug the USB-C cable.

## Getting started

1. **Memory card.** Put a microSD card (FAT32, 32 GB or smaller) in the slot. A blank card is fine; the jukebox sets up
   the folders it needs.
2. **Power.** Plug in a USB-C cable with a 5 V / 2 A charger. The light comes on.
3. **Wi-Fi.** A new jukebox has no network yet and its light **blinks magenta**. Follow
   [Connecting to Wi-Fi](#connecting-to-wi-fi). You can skip this if you will only put stories on the memory card yourself.
4. **Add a story** to a card: see the next section.

If the light **blinks red** right after power-up, the jukebox cannot read the memory card: see
[Troubleshooting](#troubleshooting).

## Adding stories

A story is an MP3 file named after the card's number. You need that number first.

### Find a card's number

1. Connect the jukebox to a computer with the USB-C cable.
2. Open a serial monitor at **115200** baud. (Any one works, for example the Arduino IDE's Serial Monitor.)
3. Drop the card on the slope. A line like this appears:

   ```
   [JUKEBOX] card 04A1B2C3 detected
   ```

The number is `04A1B2C3`. The file for this card must be called **`04A1B2C3.mp3`**, with the letters in capitals.
Numbers don't change, so write the number on the card or keep a list.

### Method 1: from your story library (needs Wi-Fi)

1. Upload `04A1B2C3.mp3` to your story library, at the top level (not inside a folder).
2. Drop the card on the jukebox. The light **breathes blue** while the story downloads, then it starts.
3. It is now saved on the memory card and plays without Wi-Fi from then on.

*Your story library* is an online storage bucket (Amazon S3) whose address was set when the jukebox firmware was
installed. Its files must be allowed to be downloaded by anyone who knows the name, so don't put anything private there.
Whoever installed the firmware can tell you the address; if you built the jukebox yourself, see the README.

### Method 2: straight onto the memory card (no Wi-Fi needed)

1. Take the microSD card out and put it in a computer.
2. Open the `music` folder (the jukebox creates it) and copy the file in, for example `music/04A1B2C3.mp3`.
3. Put the card back and power the jukebox.

### Changing a story

The jukebox never downloads a story it already has. To replace one, **delete the old file** from the `music` folder on the
memory card, then add the new one with either method.

### A note on MP3s

The sound comes out mono. A mono MP3 at 22 kHz or 44 kHz and around 64 to 128 kbps is a sensible choice. (A suggestion,
not a tested rule.)

## Playing

- **Drop a card** on the slope. The story starts from the beginning. A story that is not on the memory card yet is
  downloaded first.
- **Leave the card there.** It will not start over.
- **Drop the same card again while its story is playing (or paused)** and nothing happens. To pause or resume, use the
  button. To restart, press the button twice.
- **Drop a different card** to switch: the old story stops and the new one starts from the beginning.
- **When a story ends** it simply stops. Lift and drop the card to hear it again.
- If a download fails, lift the card and drop it again to try again.

## The button

| What you do | What happens |
| --- | --- |
| **Press once** | **Pause**. Press once more to **resume**. |
| **Press twice, quickly** | **Restart** the story from the very beginning (it plays, even if it was paused). |
| **Hold, then let go after 5 to 7 seconds** | **Forget the Wi-Fi** and open the setup page (see [Connecting to Wi-Fi](#connecting-to-wi-fi)). The music keeps playing. |
| **Hold, then let go after 7 to 10 seconds** | **Nothing.** This is the "never mind" zone: it cancels. |
| **Hold for 10 seconds or more, then let go** | **Wipe the memory card**: deletes every story and the saved Wi-Fi, stops the music and opens the setup page. |

Things to know:

- After a single press, the jukebox waits a moment (about a third of a second) in case you press a second time.
- Pausing and resuming do nothing if no story is playing.
- Dropping a new card while paused plays the new story right away.
- The button works with or without Wi-Fi.
- Holding does nothing until you **let go**. While you hold, the light tells you what letting go would do (next section).
- Holding really does forget: after unplugging and plugging back in, the jukebox starts with the setup page open.
- If the button is already held down when you plug the jukebox in, it is ignored until you let go once.

The `microbit` model has no button on the side. Its **rocker switch on the back** works like the button: switching it
**on** is pressing, switching it **off** is letting go. Flip it on and off quickly for pause or resume, and treat it like
a momentary switch. Leaving it on for 10 seconds or more and then switching it off will **wipe the memory card**.

### Wiping the memory card

Hold the button until the light blinks **red fast** (10 seconds), then let go. The jukebox stops the music, turns the light
solid red while it deletes, then opens the Wi-Fi setup page, as if it were brand new.

- It deletes every file in the `music` folder (all stories) and the `config` folder (the saved Wi-Fi). Other files on the
  card, and any folders inside `music`, are left alone.
- It **cannot be undone**. Stories you copied onto the card yourself are gone. Stories from your story library come back
  the next time you drop their card, once Wi-Fi is set up again.
- To back out, let go while the light is **fading slowly** (7 to 10 seconds) and nothing happens.

## The volume knob

- Turn it **all the way down for silence** and **all the way up for full volume**. Everything in between is smooth and
  even.
- It takes effect at once, even while a story is playing, and it is read at power-up.
- It works with or without Wi-Fi.

## The light

The light tells you what the jukebox is doing. If two things apply at once, the more important one is shown.

| Light | Meaning |
| --- | --- |
| **Red**, solid | The memory card is being wiped. Please wait. |
| **Magenta**, steady, while you hold the button | You have held 5 seconds. Let go now to open Wi-Fi setup. |
| **Red**, slowly fading in and out, while you hold the button | You have held 7 seconds. Let go now to cancel. Keep holding to get ready to wipe. |
| **Red**, fast blinking, while you hold the button | You have held 10 seconds. Let go now and the memory card is **wiped**. |
| **Green**, steady for a moment | Just connected to Wi-Fi (about 1½ seconds), then it turns blue. |
| **Blue**, steady | Connected to Wi-Fi. Ready. |
| **Amber**, steady | Not connected to Wi-Fi. Stories already on the memory card still play. This is normal if you don't use Wi-Fi. |
| **Blue**, slowly fading in and out | Downloading a story. Please wait. |
| **Magenta**, blinking | The Wi-Fi setup page is open. |
| **Red**, quick blinking for 3 seconds | That card could not be played (no Wi-Fi for a new story, a download that failed, or a damaged file). It then goes back to blue or amber. |
| **Red**, quick blinking and it never stops | The memory card could not be read. |

A card that plays successfully clears the red blink straight away.

## Connecting to Wi-Fi

The setup page opens by itself on a jukebox that has no saved network, and any time you **hold the button for 5 to 7
seconds and let go**. The light blinks magenta.

1. On your phone or laptop, join the Wi-Fi network called **`Jukebox-Setup`**. It has no password.
2. A sign-in page usually opens by itself. If it doesn't, open a browser and go to **`http://192.168.4.1/`**.
3. Type your home Wi-Fi's **name** and **password**, then press **Save and connect**.
4. When the jukebox is online, the setup page closes and the light turns steady blue.

Good to know:

- The setup page closes by itself after **5 minutes**. Hold the button for 5 to 7 seconds and let go to open it again.
- The jukebox remembers the network (on its memory card), so you only do this once. If you move the jukebox or change
  your router, hold the button for 5 to 7 seconds, let go, and enter the new details.
- If saving fails, the memory card may be locked (write-protected). Slide the lock tab to unlocked.
- The Wi-Fi name can be up to 32 characters and the password up to 63. Leave the password empty for an open network.

## Using it without Wi-Fi

You don't need Wi-Fi to listen:

- Stories already on the memory card play normally. The light is amber, which is fine.
- If the Wi-Fi drops while a story is playing, the story keeps playing. The jukebox's Wi-Fi reconnects by itself in the
  background, and the light turns green for a moment and then blue when it is back.
- A card with **no story on the memory card yet** needs the Wi-Fi. If it is down, the jukebox tries once more to connect
  and waits up to 10 seconds. If it does not come back, the light blinks red for 3 seconds. A story that is already
  playing is not interrupted. When Wi-Fi is back, lift the card and drop it again.

## Troubleshooting

| What you see | What to try |
| --- | --- |
| Red quick blinking that **never stops** after power-up | The memory card can't be read. Switch off, check it is pushed in fully, is FAT32 and is not damaged, then power on again. |
| Red blink for 3 seconds when I drop a card | The story isn't on the memory card and couldn't be downloaded. Check the file is named after the card's number, in capitals, and that Wi-Fi is connected (the light should be blue). |
| Light stays amber | It isn't on Wi-Fi. Is the router on? Was the password changed? Hold the button for 5 to 7 seconds (magenta light), let go, and enter the details again. |
| Magenta blinking and I didn't ask for it | There is no saved Wi-Fi (new jukebox, or the button was held). Set it up, or ignore it if you only use the memory card. |
| A card does nothing, no light change | Move it to the middle of the slope, flat. Cards read best near the front of the slope. If it still does nothing, the card reader may not be wired correctly. |
| Nothing happens when I drop the card that is already playing | That is on purpose: the same card does nothing while its story plays or is paused. Press the button to pause or resume, press it twice to restart, or wait for the story to end and drop the card again. |
| Download keeps failing | In the serial monitor, `HTTP 403` means the story library doesn't allow downloads, `HTTP 404` means there is no file with that exact name, `HTTP -1` means it couldn't reach the library. |
| Volume never gets to silence, or never gets loud enough | Whoever built the jukebox can adjust the knob's range; see the README. |
| Wi-Fi setup page won't open | It only opens with no saved network, or when you hold the button for 5 to 7 seconds and then let go, and it closes after 5 minutes. |
| Story plays quietly or with hiss | Try an MP3 with a higher volume level. The jukebox's sound comes from a simple 8-bit output. |

## Good to know

- **Downloading blocks the jukebox.** While a story downloads (usually a few seconds, up to 20 if the connection is
  slow), the button and the card reader don't respond. The light keeps breathing so you know it's working. If the Wi-Fi
  is down when you drop a new card, the jukebox first waits up to 10 seconds for it to come back (the light stays amber;
  a story that is already playing keeps playing) before it gives up with the red blink.
- **One card, one story.** There are no playlists and no queue.
- **Wiping is permanent.** Holding the button 10 seconds and letting go deletes every story and the saved Wi-Fi from the
  memory card. Nothing is kept aside. See [The button](#the-button).
- **Privacy of the Wi-Fi password.** It is saved as plain text on the memory card, and the setup hotspot has no password.
  Only open the setup page when you need it.
- **Public downloads.** Anyone who knows a card's number could download that story from your library, so keep it to
  stories you don't mind being public.
- **Power.** 5 V only. Use a proper USB charger and unplug to switch off.

## Open source

The jukebox is an open-source project: the firmware, the 3D-printable case designs, the wiring and this manual are all
public at **<https://github.com/mococa/esp32-jukebox>**. You can read how it works, build your own, change it, report a
problem or suggest an improvement there.
