# OrbitOS

[![GPL licensed](https://img.shields.io/badge/license-GPL-blue.svg)](https://github.com/Tanjiro-77/OrbitOS/blob/main/LICENSE)
[![Discussions](https://img.shields.io/badge/discussions-join-blue)](https://github.com/Tanjiro-77/OrbitOS/discussions)
[![Join the OrbitOS Community on Revolt](https://img.shields.io/badge/Revolt-Join-fd6671?style=flat-square)](https://rvlt.gg/dPwPs8e6)
[![Website](https://img.shields.io/website?url=https%3A%2F%2Fwww.orbitos.com%2F)](https://www.orbitos.com/)
[![GitHub Actions](https://github.com/Tanjiro-77/OrbitOS/workflows/build/badge.svg)](https://github.com/Tanjiro-77/OrbitOS/actions)

<img align="right" width="100" height="100" src="./src/mods/30-gnome-extension-arcmenu-patch/logo.svg">

OrbitOS is a custom Ubuntu-based Linux distribution that offers a familiar and easy-to-use experience for anyone moving to Linux.

If you are looking for the source code of OrbitOS 2, please check the [OrbitOS 2 repository](https://github.com/aiursoftweb/orbitos-2).

[Download OrbitOS](https://github.com/Tanjiro-77/OrbitOS/releases)

![Screenshot](./screenshot.png)

## How to build

It is suggested to use OrbitOS to build OrbitOS.

To build the OS, run the following command:

```bash
make
```

To edit the build parameters, modify the `./src/args.sh` file.

That's it. The built file will be an ISO file in the `./src/dist` directory.

Simply mount the built ISO file to an virtual machine, and you can start testing it.

## Document

[Read the document](https://github.com/Tanjiro-77/OrbitOS/wiki)

## License

This project is licensed under the GNU GENERAL PUBLIC LICENSE - see the [LICENSE](LICENSE) file for details

The open-source software included in OrbitOS is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY.

[List of open-source software included in OrbitOS](OSS.md)

## Support

For community support and discussion, please join our [OrbitOS Discussions](https://github.com/Tanjiro-77/OrbitOS/discussions).

For bug reports and feature requests, please use the [Issues](https://github.com/Tanjiro-77/OrbitOS/issues) page.

<!-- Planned future work:

* ARM support.
* WSL support.
* Docker container support.
* Layer based OS. Including: WSL\Server\Pro\Lite\Home\Workstation
* LiberOS.
* Customized installer instead of ubiquity.
* Customized apt source with our own override.
* Customized kernel with our own override. -->