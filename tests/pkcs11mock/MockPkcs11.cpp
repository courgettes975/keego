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

/*
 * Minimal PKCS#11 module used only by the tests of KEEGO. It simulates two tokens and holds no key at all:
 *  - slot 1: token "KEEGO Test Token" with one public X.509 certificate (DER file named by the environment
 *    variable KEEGO_MOCK_P11_CERT) and one private certificate object that cannot be read;
 *  - slot 2: an empty token.
 * With KEEGO_MOCK_P11_MODE=incomplete the function list lacks C_FindObjects.
 */

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#pragma pack(push, cryptoki, 1)
extern "C" {
#include <botan/pkcs11.h>
}
#pragma pack(pop, cryptoki)

namespace
{
    bool g_initialised = false;

    std::vector<unsigned char> readCertificate()
    {
        std::vector<unsigned char> data;
        const char* path = std::getenv("KEEGO_MOCK_P11_CERT");
        if (!path) {
            return data;
        }
        FILE* file = std::fopen(path, "rb");
        if (!file) {
            return data;
        }
        unsigned char buffer[1024];
        size_t n = 0;
        while ((n = std::fread(buffer, 1, sizeof(buffer), file)) > 0) {
            data.insert(data.end(), buffer, buffer + n);
        }
        std::fclose(file);
        return data;
    }

    void pad(unsigned char* destination, size_t size, const char* text)
    {
        std::memset(destination, ' ', size);
        std::memcpy(destination, text, std::min(size, std::strlen(text)));
    }

    // sessions: handle = slot id + 100. Per session: the search state.
    struct Search
    {
        bool active = false;
        size_t next = 0;
    };
    Search g_search[3];

    constexpr CK_OBJECT_HANDLE PublicCertificate = 11;
    constexpr CK_OBJECT_HANDLE PrivateCertificate = 12;

    CK_RV Initialize(void*)
    {
        if (g_initialised) {
            return CKR_CRYPTOKI_ALREADY_INITIALIZED;
        }
        g_initialised = true;
        return CKR_OK;
    }

    CK_RV Finalize(void*)
    {
        g_initialised = false;
        return CKR_OK;
    }

    CK_RV GetInfo(CK_INFO* info)
    {
        std::memset(info, 0, sizeof(*info));
        info->cryptokiVersion.major = 2;
        info->cryptokiVersion.minor = 40;
        pad(info->manufacturerID, sizeof(info->manufacturerID), "KEEGO tests");
        pad(info->libraryDescription, sizeof(info->libraryDescription), "Mock PKCS#11 module");
        info->libraryVersion.major = 1;
        info->libraryVersion.minor = 2;
        return CKR_OK;
    }

    CK_RV GetSlotList(CK_BBOOL, CK_SLOT_ID* list, CK_ULONG* count)
    {
        if (!list) {
            *count = 2;
            return CKR_OK;
        }
        if (*count < 2) {
            *count = 2;
            return CKR_BUFFER_TOO_SMALL;
        }
        list[0] = 1;
        list[1] = 2;
        *count = 2;
        return CKR_OK;
    }

    CK_RV GetSlotInfo(CK_SLOT_ID slot, CK_SLOT_INFO* info)
    {
        if (slot != 1 && slot != 2) {
            return CKR_SLOT_ID_INVALID;
        }
        std::memset(info, 0, sizeof(*info));
        pad(info->slotDescription, sizeof(info->slotDescription), slot == 1 ? "Mock reader A" : "Mock reader B");
        pad(info->manufacturerID, sizeof(info->manufacturerID), "KEEGO tests");
        info->flags = CKF_TOKEN_PRESENT;
        return CKR_OK;
    }

    CK_RV GetTokenInfo(CK_SLOT_ID slot, CK_TOKEN_INFO* info)
    {
        if (slot != 1 && slot != 2) {
            return CKR_SLOT_ID_INVALID;
        }
        std::memset(info, 0, sizeof(*info));
        pad(info->label, sizeof(info->label), slot == 1 ? "KEEGO Test Token" : "Empty Token");
        pad(info->manufacturerID, sizeof(info->manufacturerID), "KEEGO tests");
        pad(info->model, sizeof(info->model), "Mock");
        pad(info->serialNumber, sizeof(info->serialNumber), slot == 1 ? "0001" : "0002");
        info->flags = CKF_TOKEN_INITIALIZED | CKF_USER_PIN_INITIALIZED | CKF_LOGIN_REQUIRED
                      | (slot == 1 ? CKF_USER_PIN_COUNT_LOW : 0);
        return CKR_OK;
    }

    CK_RV OpenSession(CK_SLOT_ID slot, CK_FLAGS flags, void*, CK_NOTIFY, CK_SESSION_HANDLE* session)
    {
        if (slot != 1 && slot != 2) {
            return CKR_SLOT_ID_INVALID;
        }
        if (!(flags & CKF_SERIAL_SESSION)) {
            return CKR_SESSION_PARALLEL_NOT_SUPPORTED;
        }
        *session = 100 + slot;
        return CKR_OK;
    }

    CK_RV CloseSession(CK_SESSION_HANDLE)
    {
        return CKR_OK;
    }

    CK_RV FindObjectsInit(CK_SESSION_HANDLE session, CK_ATTRIBUTE*, CK_ULONG)
    {
        const CK_ULONG slot = session - 100;
        if (slot != 1 && slot != 2) {
            return CKR_SESSION_HANDLE_INVALID;
        }
        g_search[slot] = Search{true, 0};
        return CKR_OK;
    }

    CK_RV FindObjects(CK_SESSION_HANDLE session, CK_OBJECT_HANDLE* objects, CK_ULONG maximum, CK_ULONG* found)
    {
        const CK_ULONG slot = session - 100;
        *found = 0;
        if ((slot != 1 && slot != 2) || !g_search[slot].active) {
            return CKR_OPERATION_NOT_INITIALIZED;
        }
        if (slot == 1) {
            const CK_OBJECT_HANDLE all[] = {PublicCertificate, PrivateCertificate};
            while (g_search[slot].next < 2 && *found < maximum) {
                objects[(*found)++] = all[g_search[slot].next++];
            }
        }
        return CKR_OK;
    }

    CK_RV FindObjectsFinal(CK_SESSION_HANDLE session)
    {
        const CK_ULONG slot = session - 100;
        if (slot == 1 || slot == 2) {
            g_search[slot].active = false;
        }
        return CKR_OK;
    }

    CK_RV GetAttributeValue(CK_SESSION_HANDLE, CK_OBJECT_HANDLE object, CK_ATTRIBUTE* attributes, CK_ULONG count)
    {
        static const unsigned char id[] = {0x01, 0x02};
        static const char label[] = "Test certificate";
        const std::vector<unsigned char> certificate = readCertificate();

        CK_RV result = CKR_OK;
        for (CK_ULONG i = 0; i < count; ++i) {
            CK_ATTRIBUTE& a = attributes[i];
            const void* source = nullptr;
            CK_ULONG size = 0;
            CK_ULONG certType = CKC_X_509;
            switch (a.type) {
            case CKA_CERTIFICATE_TYPE:
                source = &certType;
                size = sizeof(certType);
                break;
            case CKA_VALUE:
                if (object == PrivateCertificate) {
                    a.ulValueLen = CK_UNAVAILABLE_INFORMATION; // protected by the PIN
                    result = CKR_ATTRIBUTE_SENSITIVE;
                    continue;
                }
                source = certificate.data();
                size = static_cast<CK_ULONG>(certificate.size());
                break;
            case CKA_LABEL:
                source = label;
                size = sizeof(label) - 1;
                break;
            case CKA_ID:
                source = id;
                size = sizeof(id);
                break;
            default:
                a.ulValueLen = CK_UNAVAILABLE_INFORMATION;
                result = CKR_ATTRIBUTE_TYPE_INVALID;
                continue;
            }
            if (!a.pValue) {
                a.ulValueLen = size;
            } else if (a.ulValueLen < size) {
                a.ulValueLen = CK_UNAVAILABLE_INFORMATION;
                result = CKR_BUFFER_TOO_SMALL;
            } else {
                if (size > 0) {
                    std::memcpy(a.pValue, source, size);
                }
                a.ulValueLen = size;
            }
        }
        return result;
    }
} // namespace

// The header already declares C_GetFunctionList: export it by name with the linker instead of dllexport
#pragma comment(linker, "/EXPORT:C_GetFunctionList")
extern "C" CK_RV C_GetFunctionList(CK_FUNCTION_LIST** list)
{
    static CK_FUNCTION_LIST functions = {};
    functions.version.major = 2;
    functions.version.minor = 40;
    functions.C_Initialize = Initialize;
    functions.C_Finalize = Finalize;
    functions.C_GetInfo = GetInfo;
    functions.C_GetSlotList = GetSlotList;
    functions.C_GetSlotInfo = GetSlotInfo;
    functions.C_GetTokenInfo = GetTokenInfo;
    functions.C_OpenSession = OpenSession;
    functions.C_CloseSession = CloseSession;
    functions.C_FindObjectsInit = FindObjectsInit;
    functions.C_FindObjects = FindObjects;
    functions.C_FindObjectsFinal = FindObjectsFinal;
    functions.C_GetAttributeValue = GetAttributeValue;
    const char* mode = std::getenv("KEEGO_MOCK_P11_MODE");
    if (mode && std::strcmp(mode, "incomplete") == 0) {
        functions.C_FindObjects = nullptr;
    }
    *list = &functions;
    return CKR_OK;
}
