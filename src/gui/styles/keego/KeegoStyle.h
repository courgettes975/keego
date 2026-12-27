/*
 *  Copyright (C) 2026 KEEGO contributors
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 2 or (at your option)
 *  version 3 of the License.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef KEEGO_KEEGOSTYLE_H
#define KEEGO_KEEGOSTYLE_H

#include "gui/styles/base/BaseStyle.h"

/**
 * Optional KEEGO look, chosen in View > Theme ("KEEGO light" and "KEEGO dark"): cool grey surfaces, a blue accent
 * and softer borders. It is a palette and a small stylesheet on top of BaseStyle, so the other themes are untouched.
 */
class KeegoStyle : public BaseStyle
{
    Q_OBJECT

public:
    explicit KeegoStyle(bool dark);
    QPalette standardPalette() const override;

    using BaseStyle::polish;
    void polish(QWidget* widget) override;

protected:
    QString getAppStyleSheet() const override;

private:
    bool m_dark;
};

#endif // KEEGO_KEEGOSTYLE_H
