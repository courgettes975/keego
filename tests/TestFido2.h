/*
 *  Copyright (C) 2026 KEEGO contributors (unofficial fork of KeePassXC)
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

#ifndef KEEGO_TESTFIDO2_H
#define KEEGO_TESTFIDO2_H

#include <QObject>

class TestFido2 : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();

    void testHkdfKnownAnswer();
    void testWrapUnwrapRoundTrip();
    void testWrapRejectsWrongSecretAndTampering();
    void testWrapIsBoundToCredential();

    void testEnrollAndUnlock();
    void testWrongDeviceCannotUnlock();
    void testBackupKeyUnlocksSameComponent();
    void testEnrollmentsAreIndependent();
    void testBackendFailuresArePropagated();
    void testRemoveCredential();

    void testJsonRoundTrip();
    void testJsonRejectsBadInput_data();
    void testJsonRejectsBadInput();
    void testUnknownFieldsAreIgnored();
    void testPublicCustomDataIntegration();

    void testDatabaseRoundTripWithFido2Component();

    // key alone mode (password only as recovery)
    void testPasswordWrapRoundTrip();
    void testPasswordWrapRejectsWrongPasswordAndTampering();
    void testPasswordWrapJson();
    void testPasswordWrapJsonRejectsHostileParameters_data();
    void testPasswordWrapJsonRejectsHostileParameters();
    void testKeyOnlyDatabaseOpensWithKeyOrPassword();
    void testKeyOnlyWithoutRecoveryPassword();

    // security audit regressions
    void testJsonLimits();
    void testKdbx3ConversionKeepsFido2Openable();
    void testKeyfileAndFido2ComponentOrder();
    void testWebauthnIsLoadedFromSystem32();
};

#endif // KEEGO_TESTFIDO2_H
