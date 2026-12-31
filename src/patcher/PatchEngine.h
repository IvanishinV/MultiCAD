#pragma once

#include "MemoryRelocator.h"
#include "CodePatcher.h"
#include "CodeEdit.h"
#include "ProfileBase.h"
#include "LdrNotification.h"
#include "GameDllHooks.h"
#include "Log.h"

#include <memory>

struct PatchSession
{
    RelocationHandle reloc;
    bool             active{ false };
    MemoryRelocator* relocator{};
    CodePatcher* injector{};

    PatchSession() = default;

    PatchSession(const PatchSession&) = delete;
    PatchSession& operator=(const PatchSession&) = delete;

    PatchSession(PatchSession&& other) noexcept
        : reloc{ other.reloc },
        active{ other.active },
        relocator{ other.relocator },
        injector{ other.injector }
    {
        other.relocator = nullptr;
        other.injector = nullptr;
        other.active = false;
    }
    PatchSession& operator=(PatchSession&& other) noexcept
    {
        if (this != &other)
        {
            reloc = other.reloc;
            active = other.active;
            relocator = other.relocator;
            injector = other.injector;

            other.relocator = nullptr;
            other.injector = nullptr;
            other.active = false;
        }
        return *this;
    }

    void Unapply()
    {
        if (!active)
            return;
        if (relocator)
            relocator->revert(reloc);
        active = false;
    }

    ~PatchSession()
    {
        Unapply();
    }
};

class PatchEngine
{
public:
    PatchEngine(std::unique_ptr<MemoryRelocator> relocator,
        std::unique_ptr<CodePatcher> injector)
        :
        relocator_(std::move(relocator)),
        injector_(std::move(injector))
    { }

    bool Apply(const ModuleInfo& mod, const IPatchSpecSet& profile, PatchSession& outSession)
    {
        outSession.relocator = relocator_.get();
        outSession.injector = injector_.get();

        // 1) Relocations first (so hooks see final addresses)
        if (!relocator_->apply(mod, profile.relocations(), outSession.reloc))
        {
            Log::Write("patches: the buffers could not be moved");
            return false;
        }

        GameDllHooks::initRelocs(outSession.reloc.gaps);

        // 2) Hooks
        if (!injector_->apply(mod, profile.hooks(), profile.patches()))
        {
            Log::Write("patches: the hooks could not be written");
            relocator_->revert(outSession.reloc);
            return false;
        }

        Log::Write("patches: applied");

        // 3) Features, each on its own
        GameGlobals globals(mod.base);
        globals.addReloc(outSession.reloc.gaps);

        for (const FeatureSpec& feature : profile.features())
        {
            CodeEdit code(mod, globals);
            const char* const state = feature.install(code);
            Log::Write("%s: %s", feature.name, state);
        }

        outSession.active = true;
        return true;
    }

    void Shutdown() { }

private:
    std::unique_ptr<MemoryRelocator> relocator_;
    std::unique_ptr<CodePatcher> injector_;

    PatchSession currentSession_;
};
