
import spotipy
from spotipy.oauth2 import SpotifyOAuth
from getpass import getpass

# Spotify credentials
CLIENT_ID = input("Enter your Client ID: ")
CLIENT_SECRET = getpass("Enter your Client Secret: ")
REDIRECT_URI = "http://127.0.0.1:8888/callback"

# Permission to read currently playing music
SCOPE = "user-read-currently-playing"

# Connect to Spotify
sp = spotipy.Spotify(
    auth_manager=SpotifyOAuth(
        client_id=CLIENT_ID,
        client_secret=CLIENT_SECRET,
        redirect_uri=REDIRECT_URI,
        scope=SCOPE,
        cache_path=".spotify_cache"
    )
)

# Get currently playing song
current = sp.current_user_playing_track()

if current and current.get("item"):
    track = current["item"]

    song = track["name"]
    artist = ", ".join(a["name"] for a in track["artists"])
    album = track["album"]["name"]

    progress = current["progress_ms"] or 0
    duration = track["duration_ms"]

    percentage = (progress / duration) * 100

    print("Song:", song)
    print("Artist:", artist)
    print("Album:", album)
    print("Progress:", progress, "ms")
    print("Duration:", duration, "ms")
    print("Percentage:", round(percentage, 2), "%")
    print("Playing:", current["is_playing"])

else:
    print("No song currently playing.")
