#include "account.h"
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.System.h>
#include <mutex>
#include <thread>
#include <vector>
#include "files.h"
#include "images.h"

namespace {
std::mutex g_lock;
std::shared_ptr<const Account> g_account = std::make_shared<const Account>();
}

void LoadAccount(HWND notify) {
    std::thread([notify] {
        try {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
            Account a;
            try {
                using namespace winrt::Windows::System;
                if (const User user = User::GetDefault()) {
                    a.name = winrt::unbox_value_or<winrt::hstring>(user.GetPropertyAsync(KnownUserProperties::DisplayName()).get(), L"");
                    if (const auto ref = user.GetPictureAsync(UserPictureSize::Size208x208).get()) {   // null: no picture
                        const auto stream = ref.OpenReadAsync().get();
                        winrt::Windows::Storage::Streams::DataReader reader(stream.GetInputStreamAt(0));
                        const auto size = uint32_t(stream.Size());
                        reader.LoadAsync(size).get();
                        std::vector<uint8_t> bytes(size);
                        reader.ReadBytes(bytes);
                        a.picture = DecodeImage(bytes.data(), bytes.size(), kAccountPx, kAccountPx);
                    }
                }
            } catch (const winrt::hresult_error& e) {
                Log("account: can't read the user (0x%08lx)", static_cast<unsigned long>(e.code()));
            }
            if (a.name.empty()) {   // fall back to the account name
                wchar_t name[256] = L"";
                DWORD size = 256;
                if (GetUserNameW(name, &size)) a.name = name;
            }
            const std::lock_guard lock(g_lock);
            g_account = std::make_shared<const Account>(std::move(a));
        } catch (...) {   // out of memory, say (std::bad_alloc): CurrentAccount() stays as it was
            Log("account: can't read the user");
        }
        PostMessageW(notify, kAccountMessage, 0, 0);
        winrt::uninit_apartment();
    }).detach();
}

std::shared_ptr<const Account> CurrentAccount() {
    const std::lock_guard lock(g_lock);
    return g_account;
}
