#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Starts a game the way its launcher does, seen from outside: the same program
names, the same environment, the same family of processes.

  launch.py steam  <appid> <folder> <output>      a Linux game with two network processes, the second without Steam's marks
  launch.py proton <appid> <arena.exe> <output>   a Windows game whose wineserver was there before it;
                                                  with $PROTON set to a Proton folder, in that, as Steam does it
  launch.py lutris <title> <folder> <output>
  launch.py heroic <app name> <folder> <output>
"""
import os, subprocess, sys

here = os.path.dirname(os.path.abspath(__file__))
self = os.readlink("/proc/self/exe")          # not sys.executable: these go by other names
how, which, what, out = sys.argv[1:5]


def game(to, env):
    """Loads for a while, then plays."""
    wait = os.environ.get("LOAD", "0.3")            # seconds; real games are rarely this quick
    code = f"import time,sys,runpy; time.sleep({wait}); sys.argv=['game.py','client']; runpy.run_path({here + '/game.py'!r}, run_name='__main__')"
    return subprocess.Popen([self, "-u", "-c", code], stdin=subprocess.PIPE, stdout=open(to, "w"), env=env, cwd=what if os.path.isdir(what) else None)


def named(name, *args, env=None):
    return subprocess.Popen([name, *args], executable=self, env=env)


env = dict(os.environ)
if how == "steam":             # steam -> reaper -> the game -> its helper
    named("steam", __file__, "steam-client", which, what, out).wait()
elif how == "steam-client":
    env.update(SteamAppId=which, SteamGameId=which)
    named("reaper", __file__, "reaper", which, what, out, "SteamLaunch", "AppId=" + which, "--", env=env).wait()
elif how == "reaper":
    a, b = game(out, env), game(out + ".child", {"PATH": env["PATH"]})
    a.wait(); b.kill()
elif how == "proton" and env.get("PROTON"):
    env.update(SteamAppId=which, SteamGameId=which, STEAM_COMPAT_INSTALL_PATH=os.path.dirname(what), STEAM_COMPAT_DATA_PATH=env["HOME"] + "/compat", STEAM_COMPAT_CLIENT_INSTALL_PATH=env["HOME"] + "/.local/share/Steam")
    os.makedirs(env["STEAM_COMPAT_DATA_PATH"], exist_ok=True)
    subprocess.run([self, env["PROTON"] + "/proton", "waitforexitandrun", what, "Z:" + out.replace("/", "\\")], cwd=os.path.dirname(what), env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
elif how == "proton":
    env.update(WINEDEBUG="-all", WINEDLLOVERRIDES="mscoree,mshtml=")
    subprocess.run(["wine", "wineboot"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    env.update(SteamAppId=which, SteamGameId=which, STEAM_COMPAT_INSTALL_PATH=os.path.dirname(what))
    subprocess.run(["wine", "./" + os.path.basename(what), "Z:" + out.replace("/", "\\")], cwd=os.path.dirname(what), env=env, stderr=subprocess.DEVNULL)
elif how == "lutris":
    env.update(LUTRIS_GAME_UUID="0b5e-1", GAME_NAME=which)
    game(out, env).wait()
elif how == "heroic":
    env.update(HEROIC_APP_NAME=which)
    game(out, env).wait()
