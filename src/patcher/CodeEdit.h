#pragma once

#include "GameGlobals.h"
#include "Log.h"
#include "PatchTypes.h"

#include <array>
#include <cstring>
#include <span>
#include <vector>

// The places in the game's code one feature relies on. branch(), operand() and bytes() each say
// what the game has at a place, and may put something of ours there. apply() writes all of it,
// or nothing when one place holds something else. Places and addresses are RVAs.
class CodeEdit
{
public:
    CodeEdit(const ModuleInfo& module, GameGlobals& globals) : module_(module), globals_(globals) {}

    template<typename T>
    T* at(const uintptr_t rva)
    {
        return globals_.getPtr<T>(rva);
    }

    // A call or a jmp to `target`. It goes to `ours` instead, and stays the one it is. Returns
    // the target, for `ours` to go on to.
    template<typename F>
    F* branch(const uintptr_t place, const uintptr_t target, F* const ours = nullptr)
    {
        void* const game = at<void>(target);
        const U8 opcode = inModule(place, kBranchSize) && *address(place) == kJmp ? kJmp : kCall;

        edit(place, branchBytes(opcode, place, game),
             ours ? branchBytes(opcode, place, reinterpret_cast<const void*>(ours)) : Bytes{});
        return reinterpret_cast<F*>(game);
    }

    // An instruction's address operand, naming `data`. It names `ours` instead. Returns the data.
    template<typename T>
    T* operand(const uintptr_t place, const uintptr_t data, T* const ours = nullptr)
    {
        T* const game = at<T>(data);
        edit(place, addressBytes(game), ours ? addressBytes(ours) : Bytes{});
        return game;
    }

    // These instructions. A jmp to `stub` takes the place of the first five bytes.
    void bytes(const uintptr_t place, const std::span<const U8> game, void(*const stub)() = nullptr)
    {
        edit(place, { game.begin(), game.end() },
             stub ? branchBytes(kJmp, place, reinterpret_cast<const void*>(stub)) : Bytes{});
    }

    // Everything named so far is what the game has, and could be written.
    bool ok() const { return ok_; }

    // What to log about the feature.
    const char* apply()
    {
        if (!ok_)
            return "off, the game code does not match";

        for (Write& w : writes_)
        {
            if (!VirtualProtect(w.at, w.bytes.size(), PAGE_EXECUTE_READWRITE, &w.oldProtect))
            {
                ok_ = false;
                return "off, the game code could not be written";
            }
        }

        for (const Write& w : writes_)
            std::memcpy(w.at, w.bytes.data(), w.bytes.size());

        // Backwards: of two writes to one page, only the first saw its real protection.
        for (auto w = writes_.rbegin(); w != writes_.rend(); ++w)
        {
            VirtualProtect(w->at, w->bytes.size(), w->oldProtect, &w->oldProtect);
            FlushInstructionCache(GetCurrentProcess(), w->at, w->bytes.size());
        }

        return "on";
    }

private:
    using Bytes = std::vector<U8>;

    struct Write
    {
        U8*   at;
        Bytes bytes;
        DWORD oldProtect{};
    };

    static constexpr U8     kCall = 0xE8;
    static constexpr U8     kJmp = 0xE9;
    static constexpr size_t kBranchSize = 5;

    U8* address(const uintptr_t place) const { return reinterpret_cast<U8*>(module_.base + place); }

    bool inModule(const uintptr_t place, const size_t size) const
    {
        return place < module_.imageSize && size <= module_.imageSize - place;
    }

    static Bytes addressBytes(const void* const p)
    {
        return PatchSpec::to_bytes(static_cast<U32>(reinterpret_cast<uintptr_t>(p)));
    }

    Bytes branchBytes(const U8 opcode, const uintptr_t place, const void* const target) const
    {
        const uintptr_t next = module_.base + place + kBranchSize;
        return PatchSpec::concat({ opcode }, static_cast<U32>(reinterpret_cast<uintptr_t>(target) - next));
    }

    // Ours may be there already, from an earlier load of the same dll.
    void edit(const uintptr_t place, const Bytes& game, Bytes ours)
    {
        const auto holds = [&](const Bytes& bytes)
        {
            return inModule(place, bytes.size()) && std::memcmp(address(place), bytes.data(), bytes.size()) == 0;
        };

        if (!holds(game) && (ours.empty() || !holds(ours)))
        {
            if (ok_)
                Log::Write("unexpected game code at %X", static_cast<unsigned>(place));

            ok_ = false;
            return;
        }

        if (!ours.empty())
            writes_.push_back({ address(place), std::move(ours) });
    }

    const ModuleInfo&  module_;
    GameGlobals&       globals_;
    std::vector<Write> writes_;
    bool               ok_{ true };
};
