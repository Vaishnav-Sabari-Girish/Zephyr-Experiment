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

If you have `just` install run

```bash
just build
just size 
just clean
just check <config_name>   # Eg: just check GPIO
just dts <dts_node>        # Eg: just check button0
```

Or run:

```bash 
./scripts/batch_build.d          # To build 
./scripts/batch_clean.d          # To clean
./scripts/batch_size.d           # To check binary size
./scripts/batch_check.d <config_name>         # To check the enabled and disabled configs in KConfig
./scripts/batch_dts.d   <dts_node>            # To check the data regarding specific DTS node
```
