#ifdef _WIN32

#include "LocalSocket.h"
#include <aclapi.h>
#include <sddl.h>
#include <chrono>
#include <cstdlib>
#include <vector>

namespace spritz::mcp
{
namespace
{
template <class T>
using LocalMemory = std::unique_ptr<T, decltype (&LocalFree)>;

/** The current user's security identifier as text, S-1-5-21-..., or nothing if Windows won't say. */
std::string currentUser()
{
    HANDLE token = nullptr;
    if (! OpenProcessToken (GetCurrentProcess(), TOKEN_QUERY, &token)) return {};

    DWORD size = 0;
    GetTokenInformation (token, TokenUser, nullptr, 0, &size);
    std::vector<char> data (size);
    std::string result;
    LPSTR text = nullptr;

    if (size > 0 && GetTokenInformation (token, TokenUser, data.data(), size, &size)
         && ConvertSidToStringSidA (reinterpret_cast<TOKEN_USER*> (data.data())->User.Sid, &text))
        result = LocalMemory<char> (text, &LocalFree).get();

    CloseHandle (token);
    return result;
}

bool isOwnedBy (HANDLE pipe, const std::string& user)
{
    PSID owner = nullptr;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (GetSecurityInfo (pipe, SE_KERNEL_OBJECT, OWNER_SECURITY_INFORMATION, &owner, nullptr, nullptr, nullptr, &descriptor) != ERROR_SUCCESS) return false;

    const LocalMemory<void> freeDescriptor (descriptor, &LocalFree);
    LPSTR text = nullptr;
    return ConvertSidToStringSidA (owner, &text) && user == LocalMemory<char> (text, &LocalFree).get();
}

class PipeListener final : public LocalListener
{
public:
    PipeListener (std::string n, asio::io_context& c, std::function<void (LocalSocket)> f)
        : name (std::move (n)), context (c), next (c), retry (c), onClient (std::move (f)) {}

    /** Makes the instance of the pipe that the next client connects to. */
    Status prepare (bool isFirst)
    {
        // Owned by this user, who has full access. Nobody else has any.
        const auto user = currentUser();
        PSECURITY_DESCRIPTOR descriptor = nullptr;
        if (user.empty() || ! ConvertStringSecurityDescriptorToSecurityDescriptorA (("O:" + user + "D:P(A;;GA;;;" + user + ")").c_str(),
                                                                                    SDDL_REVISION_1, &descriptor, nullptr))
            return Error { "Windows didn't say who the current user is" };

        const LocalMemory<void> freeDescriptor (descriptor, &LocalFree);
        SECURITY_ATTRIBUTES security { sizeof (SECURITY_ATTRIBUTES), descriptor, FALSE };

        const auto pipe = CreateNamedPipeA (name.c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | (isFirst ? FILE_FLAG_FIRST_PIPE_INSTANCE : 0),
                                            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
                                            PIPE_UNLIMITED_INSTANCES, 65536, 65536, 0, &security);

        if (pipe == INVALID_HANDLE_VALUE)
            return Error { isFirst && GetLastError() == ERROR_ACCESS_DENIED ? "another window of the application is already serving agents"
                                                                            : "can't create the pipe " + name };
        next = LocalSocket (context, pipe);
        return Ok {};
    }

    void accept()
    {
        asio::windows::overlapped_ptr operation (context, [this] (asio::error_code error, std::size_t)
        {
            if (error == asio::error::operation_aborted) return;
            if (! error) onClient (std::move (next));
            if (prepare (false)) return accept();

            retry.expires_after (std::chrono::seconds (1));
            retry.async_wait ([this] (asio::error_code e) { if (! e && prepare (false)) accept(); });
        });

        const auto isConnected = ConnectNamedPipe (next.native_handle(), operation.get());
        const auto problem = GetLastError();

        if (isConnected || problem == ERROR_IO_PENDING)    operation.release();
        else if (problem == ERROR_PIPE_CONNECTED)          operation.complete ({}, 0);
        else                                               operation.complete (asio::error_code ((int) problem, asio::error::get_system_category()), 0);
    }

private:
    std::string name;
    asio::io_context& context;
    LocalSocket next;
    asio::steady_timer retry;
    std::function<void (LocalSocket)> onClient;
};
}

std::string defaultAddress()
{
    if (const auto* name = std::getenv ("SPRITZ_DJ_SOCKET"); name != nullptr && *name != 0) return name;
    return "\\\\.\\pipe\\spritz-dj-" + currentUser();
}

Result<LocalSocket> connectTo (const std::string& address, asio::io_context& context)
{
    // Identification only: the server can see who this is but can't act as them.
    const auto open = [&] { return CreateFileA (address.c_str(), GENERIC_READ | GENERIC_WRITE | READ_CONTROL, 0, nullptr, OPEN_EXISTING,
                                                FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr); };
    auto pipe = open();

    // The server is between two clients.
    if (pipe == INVALID_HANDLE_VALUE && GetLastError() == ERROR_PIPE_BUSY && WaitNamedPipeA (address.c_str(), 1000))
        pipe = open();

    if (pipe == INVALID_HANDLE_VALUE) return Error { "nothing listens at " + address };
    LocalSocket socket (context, pipe);
    if (! isOwnedBy (pipe, currentUser())) return Error { address + " belongs to another user" };
    return socket;
}

Result<std::unique_ptr<LocalListener>> LocalListener::open (const std::string& address, asio::io_context& context, std::function<void (LocalSocket)> onClient)
{
    // Wine lets a second program add to the pipe in spite of FIRST_PIPE_INSTANCE, so ask as well.
    if (connectTo (address, context)) return Error { "another window of the application is already serving agents" };

    auto listener = std::make_unique<PipeListener> (address, context, std::move (onClient));
    if (auto status = listener->prepare (true); ! status) return status.error();
    listener->accept();
    return std::unique_ptr<LocalListener> (std::move (listener));
}
}

#endif
