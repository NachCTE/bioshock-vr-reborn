# 2026-08-23 - defaults promoted from the headset session

`RotFollow::HorizontalOnly`, scripted-scene turn ON, engine-owns-hands ON,
hide-rig ON, and BS1 opting into `CineDrive::Off` so the head keeps steering
through a cutscene. The cine-drive default is set **from the adapter**, not by
moving core's default, because BS2 and Infinite have never been tested with it
and keep the authored behaviour they ship with today.

The gameplay rotation freeze stays default OFF - it is the one of these that has
not yet been judged working in a headset.
