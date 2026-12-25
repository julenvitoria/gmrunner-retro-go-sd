# The core SDK's licences

`port/sdk` is the core SDK of [sylverb's Retro-Go SD firmware](https://github.com/sylverb/game-and-watch-retro-go-sd)
(see `SDK_VERSION`), as it comes, under that firmware's GPL v2. Some of its headers are
others' and keep their own licences, whose texts were missing from the snapshot and are
added here:

- `include/Drivers/STM32H7xx_HAL_Driver`: STMicroelectronics' STM32H7 HAL, BSD-3-Clause
  ([LICENSE.md](include/Drivers/STM32H7xx_HAL_Driver/LICENSE.md)).
- `include/Drivers/CMSIS/Include`: Arm's CMSIS, Apache-2.0
  ([LICENSE.txt](include/Drivers/CMSIS/LICENSE.txt)).
- `include/Drivers/CMSIS/Device/ST/STM32H7xx`: STMicroelectronics' CMSIS device files,
  Apache-2.0 ([LICENSE.md](include/Drivers/CMSIS/Device/ST/STM32H7xx/LICENSE.md)).
- `include/Core/Src/porting/lib/FatFs`: ChaN's FatFs headers, under FatFs's own BSD-style
  licence, written at the top of each file.
- `include/Core/Inc/bilinear.h`: OpenMV's, MIT, written at the top of the file.
- `include/Core/Inc`, the rest: the firmware's own headers, some made from STMicroelectronics'
  templates, as the firmware has them.
