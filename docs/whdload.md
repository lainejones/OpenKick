# Testing with WHDLoad

`tests/whdquit.S` (`make out/whdquit.slave`) is the smallest "game": it takes the machine over for three seconds and quits. `WHDLoad whdquit.slave NoReq` twice in a row must come back twice. It hung a real 68060 machine once: see keyboard.device in `docs/input.md`.

Real games: `WHDLoad GAME.slave Preload NoReq SplashDelay=0 TimeOut=750` ends by itself after 15 s (the number is in 1/50 s). Then look whether the disks, the network and `out/timalive` still work: the game may have
taken the timers (`docs/timer.md`). With `NoReq` and a Kickstart file missing in `DEVS:Kickstarts` WHDLoad tries for ever, with 3.1 as well. If the machine stands still but has vertical blanks, start
`Run >NIL: afterdump` before the game: 20 s later it says over the bus what waits for what (`tests/aftershow.py`).
