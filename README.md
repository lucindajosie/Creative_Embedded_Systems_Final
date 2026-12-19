# Light-up Model Record Player
💡🪩🎶🎧🎼 Model of a record player that works in tandem with your Spotify where the tonearm moves based on how far into a song you are and creates ambient lighting that is color coded to album covers 🎼🎧🎶🪩💡

<img width="480" height="270" alt="RecordPlayer" src="https://github.com/user-attachments/assets/d8b31092-a798-4f36-91ba-817e5884a71e" />

#### ‼️Prerequisite: must have Spotify premium‼️

## Components
* ESP32
* 8 LED Neopixel strip
* Soldering iron/solder
* Resistor
* Tape
* Acrylic paint
* Arduino IDE
* Arduino C++
* Onshape
* Cura
* 3d printer
* Servo motor
* Jumper cables
* Python
* Breadboard
* USB-C cable
  
## Libraries
* TFT_eSPI library
* WiFi library
* WiFiClientSecure
* HTTPClient
* Arduino_JSON
* ESP32Servo
* time
* Adafruit NeoPixel
* TJpg_Decoder

## Setup
### Fabrication
* Download the onshape parts as STL files
* Use Cura to slice and 3d print (do two separate prints so that there is enough room for all parts
* Paint pieces to fit your creative vision
* Attach vinyl to the lid
* Attach feet to bottom of enclosure
* Rest servo motor in its stand
* Put ESP32 in its stand
* Attach the custom tonearm to the servo horn
* Solder 3 wires to the Neopixel strip
* Follow the fritzing diagram below to wire the ESP32, servo motor, and neopixel strip. The ESP32 and servo motor wires should stick out the hole in the back of the box
  <img width="803" height="341" alt="Screenshot 2026-12-18 at 8 21 54 PM" src="https://github.com/user-attachments/assets/b5ecda8a-1c83-4f8b-89cd-d3816a4ca1ab" />
* Tape the Neopixel strip to the recess in the bottom of the enclosure
### Arduino setup
* Go to Library Manager (Tools > Manage Library) then search for and install the above libraries
* Open FinalProjectRecordPlayer/FinalProjectRecordPlayer.ino in Arduino
### Spotify API setup
* Log into the Spotify developer application
* Create a Spotify developer application
* Set the redirect URI to http://127.0.0.1:8888/callback
* Get your Client ID and Client Secret
* Run spotify_test.py
* Get your refresh token
* Create a file named secrets.h in Arduino sketch and add Client ID, Client Secret, and refresh token
### Wifi
* Change the network name and password in Arduino code to match your desired wifi
### Uploading
* Connect your ESP32 to your computer with a usb-c cable (the cable should stick out the slot in the back of the enclosure)
* Select your board (Tools > Boards > esp32 > ESP32 Dev Module)
* Select your port (Tools > Port > _your_port_)
* Play music from your Spotify
* Press Upload in the top left corner

## How to Use
* Set it up on your desk and let it play while you listen to music!
* To see the tonearm move more dramatically, skip to the ends and beginnings of songs to watch it change
* Place the record player on a flat surface to experience the ambient glow
