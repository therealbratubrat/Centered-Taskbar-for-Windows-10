# Centered Taskbar for Windows 10

**1.0**

![Light and dark modes](themes.jpg)

**Windows 10 22H2 x64** · [@therealbratubrat](https://github.com/therealbratubrat)

[Download the portable EXE](./Centered%20Taskbar%20for%20Windows%2010.exe?raw=true) · [Windhawk source](center10.wh.cpp)

Center Start and app icons on each monitor. The Start icon follows Windows light and dark modes. The clock stays on the right.

## Скачать без Windhawk

Скачайте EXE по ссылке выше. Первый запуск включает оформление до выхода из системы, повторный — выключает. Установка и права администратора не нужны. Не запускайте обе версии одновременно.

## Choose one version

- **Portable** — run the unsigned EXE once to start, again to restore the stock layout. No installer, no automatic startup. Explorer can briefly reposition icons during tray changes.
- **Windhawk** — choose Create a New Mod, replace the template with the entire contents of center10.wh.cpp and compile. Use the Windhawk toggle to disable it. This version also intercepts Explorer layout changes before painting.

Use bottom taskbars with icon-only buttons. Tested at 100% scaling. The first Start opening may still depend on shell timing. A small jump is possible when closing a middle app.

SHA-256 of the portable EXE

0A2FB725A879479BF798872F4319A91E0B32A2FFFE3A42A273561CA7B380A1BE
