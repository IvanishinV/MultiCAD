#include "pch.h"
#include "SaveMessage.h"

#include "CodeEdit.h"

#include <cstring>

// The save command's handler posts message 56 of intrtext.dat. Nothing else shows it, the results
// of a match are messages 33 to 36.
constexpr uintptr_t kPostCall = 0x7624E;
constexpr uintptr_t kPost = 0x30F50;

// The text's own arguments are two dwords.
using PostFn = void __cdecl(void* self, S32 a2, S32 a3, char* text, U32 arg1, U32 arg2);

static PostFn* g_post{ nullptr };

// cp1251, ~...~ are the game's own tags.
static constexpr char kWrong[] =
    "~plrcname V1~ \xe7\xe0\xea\xee\xed\xf7\xe8\xeb \xe8\xe3\xf0\xf3 \xf1\xee \xf1\xf7\xe5\xf2\xee\xec ~pushclr clr 5 \x01 V9 popclr~.";
static constexpr char kRight[] =
    "~plrcname V1~ \xf1\xee\xf5\xf0\xe0\xed\xe8\xeb \xe8\xe3\xf0\xf3 ~pushclr clr 5 \x01 V9 popclr~.";
static_assert(sizeof(kRight) <= sizeof(kWrong));

// The text is the game's own copy, read from the archive when the match starts.
static void CorrectMessage(char* const text)
{
    if (std::strcmp(text, kWrong) == 0)
        std::memcpy(text, kRight, sizeof(kRight));
}

static void __cdecl PostSaved(void* const self, const S32 a2, const S32 a3, char* const text, const U32 arg1, const U32 arg2)
{
    CorrectMessage(text);
    g_post(self, a2, a3, text, arg1, arg2);
}

FeatureSpec SaveMessage::Feature()
{
    return { "save message fix", [](CodeEdit& code)
    {
        g_post = code.branch(kPostCall, kPost, &PostSaved);
        return code.apply();
    } };
}
