# How to add the 3D models

You make the models on a PC, then move them to your phone. You only have to do this once.

## Step 1: Get these ready

- A PC with [Orre Launcher](https://github.com/chasem-dev/orre-launcher)
- Your own copy of Ultra Sun or Ultra Moon, as a decrypted `.3ds` file
- Optional: your own copy of Pokémon Battle Revolution, for the Gen 4 models

## Step 2: Make the models on your PC

1. Open Orre Launcher.
2. Go to **Settings > Later generations**.
3. Turn on the generations you want.
4. Scroll down to **Pokémon models**.
5. Next to **3DS Pokémon ROM**, click **Choose ROM** and pick your `.3ds` file.
6. If you have Battle Revolution, click **Choose disc** next to **Battle Revolution disc** and pick it.
7. If you see **Make now**, click it.
8. Wait for it to finish.

## Step 3: Put them in a zip

1. Press **Windows + R**, paste this and press Enter:

   ```
   %APPDATA%\colosseum-launcher
   ```

2. Click the **usum-models** folder.
3. If you used Battle Revolution, hold **Ctrl** and click the **battle-revolution** folder too.
4. Right-click and choose **Compress to > ZIP file**. On Windows 10 it's **Send to > Compressed (zipped) folder**.
5. Name it **Orre Models.zip**.

Zip the folders themselves. Don't open them and zip what's inside, and don't zip the whole **colosseum-launcher** folder.

**Want a smaller zip?** If you have [Python](https://www.python.org/downloads/), download [models_zip.py](../tools/models_zip.py) and run `python models_zip.py "Orre Models.zip"` in the same folder. It leaves out the files your phone doesn't need.

## Step 4: Add them to your phone

1. Copy **Orre Models.zip** to your phone.
2. Open OrreiOS or OrreDROID.
3. Go to **Settings > Later generations**.
4. Turn on the same generations you picked on your PC.
5. Scroll down to **Pokémon models**.
6. Next to **Pokémon models file**, tap **Import**.
7. Pick **Orre Models.zip** and wait for it to finish.

## If something goes wrong

- **It says your game is encrypted:** you need a decrypted copy. GodMode9 can make one from your cartridge.
- **It won't take your game file:** it has to be a `.3ds` file, not a `.cia` or a zip.
- **It says no models are made yet:** go back to Step 2 and let it finish.
- **It says the zip has no models:** do Step 3 again and make sure you zip the folders themselves.
- **It says there isn't enough room:** free up some space. The zip can be a few GB, and it needs more room to unpack.
- **Some Pokémon are still dolls:** turn on their generation on your PC, then do Steps 2 to 4 again.

Please don't ask for finished models or share yours. They come from the games.
