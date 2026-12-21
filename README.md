# Zephyr Programs

> [!IMPORTANT]
> Development is done on
> [Codeberg](https://codeberg.org/Vaishnav-Sabari-Girish/Zephyr-Experiment) with
> a mirror in
> [GitHub](https://github.com/Vaishnav-Sabari-Girish/Zephyr-Experiment)

This repo contains a list of programs written using Zephyr RTOS for the
following boards

1. [STM32 Nucleo L433RC-P](./nucleo-l433rc-p/README.md)
2. [Nordic nrf52840dk](./nrf52840dk/README.md)
3. [NXP FRDM-MCXA156](./frdm_mcxa156/README.md)
4. [NXP FRDM-MCXN236](./frdm_mcxn236/README.md)
5. [Waveshare RP2040-Zero](./rp2040_zero/README.md)
6. [Pro Micro nRF52840](./nrf52840_promicro/README.md)

## Steps for reproduction of environment

Install the Zephyr SDK by following the instructions on their
[official documentation](https://docs.zephyrproject.org/latest/develop/toolchains/zephyr_sdk.html#toolchain-zephyr-sdk-install)

Create a `$HOME/zephyrproject/` directory to store the source code of Zephyr
RTOS

After running the commands given in this part of the
[documentation](https://docs.zephyrproject.org/latest/develop/getting_started/index.html#getting-started-guide)
which is *Getting Started* and activating the Virtual Environment, make sure to
assign the environment variable `ZEPHYR_BASE` to the path where you have stored
`zephyrproject/` folder i.e if it is in `$HOME` add the following line to your
`~/.bashrc` or `~/.zshrc`

```bash
export ZEPHYR_BASE="$HOME/zephyrproject/zephyr/"
```

This allows you to create zephyr apps anywhere in your system.

## Scripts

I have created scripts for making user experience better.

It uses [`nob.h`](https://github.com/tsoding/nob.h/) for the scripts. So you
need to compile that first

```bash
# Using gcc
gcc nob.c -o nob

# Using clang
clang nob.c -o nob

# Using zig
zig cc nob.c -o nob    # Minimum zig version is 0.15.2
```

Then to see which scripts can be run:

```bash
./nob --help
```
