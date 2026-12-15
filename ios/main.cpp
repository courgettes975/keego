/*
 *  Copyright (C) 2026 KEEGO contributors (unofficial fork of KeePassXC)
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 2 or (at your option)
 *  version 3 of the License.
 */

#include "MainWindow.h"

#include "crypto/Crypto.h"

#include <QApplication>

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("KEEGO"));
    QApplication::setApplicationVersion(QStringLiteral("0.1.0"));

    // Botan / Argon2 initialisation; without it the databases cannot be decrypted
    if (!Crypto::init()) {
        return 1;
    }

    MainWindow window;
    window.show();
    return app.exec();
}
