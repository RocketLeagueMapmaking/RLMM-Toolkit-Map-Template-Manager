#pragma once

#include <QByteArray>
#include <QImage>

// The format of textures without transparency. Both sides have to be multiples of 4
QByteArray compressDxt1(const QImage& image);
