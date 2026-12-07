#include "../../Engine.h"
#include "Core/WebAuth/skStr.h"


#pragma optimize("", off)

namespace SDK {

    std::string Instance::Name() const {

        std::string out = XS("invalid_str");
        if (Address) {
            uintptr_t NameContainer = Driver->Read<uintptr_t>(Address + Offsets::Instance::NameContainer);
            if (NameContainer) out = Driver->Read_String(NameContainer + Offsets::Instance::Name);
        }
        return out;
    }

    std::string Instance::Text() const {

        const std::string out = Driver->Read_String(this->Address + Offsets::GuiObject::Text);
        return out;
    }

    std::string Instance::Class() const {

        std::string out = "?";
        if (Address) {
            uintptr_t Descriptor = Driver->Read<uintptr_t>(Address + Offsets::Instance::ClassDescriptor);
            if (Descriptor) {
                uintptr_t StringPointer = Driver->Read<uintptr_t>(Descriptor + 0x8);
                if (StringPointer) out = Driver->Read_String(StringPointer);
            }
        }
        return out;
    }

    Instance Instance::Parent() const {

        Instance out;
        if (Address) out = Driver->Read<Instance>(Address + Offsets::Instance::Parent);
        return out;
    }

    std::vector<Instance> Instance::Children() const {

        std::vector<Instance> Container;
        if (Address && Driver && Driver->Get_Handle()) {
            const auto kids = Driver->Read<uintptr_t>(Address + Offsets::Instance::ChildrenStart);
            if (kids && kids > 0x10000ull) {
                const auto begin = Driver->Read<uintptr_t>(kids);
                const auto end = Driver->Read<uintptr_t>(kids + Offsets::Instance::ChildrenEnd);
                // Bound the walk — stale end after teleport/leave used to OOM.
                if (begin && end && begin < end && begin > 0x10000ull) {
                    Container.reserve(32);
                    int n = 0;
                    for (auto at = begin; at < end && n < 4096; at += 16, ++n)
                    {
                        const auto child = Driver->Read<uintptr_t>(at);
                        if (child && child > 0x10000ull)
                            Container.emplace_back(Instance(child));
                    }
                }
            }
        }
        return Container;
    }

    Instance Instance::Find_First_Child(const std::string& Name) const {

        Instance out;
        if (Address && !Name.empty()) {
            for (Instance Child : Children())
            {
                if (!Child.Address) continue;
                if (Child.Name() == Name) { out = Child; break; }
            }
        }
        return out;
    }

    Instance Instance::Find_First_Child_Of_Class(const std::string& Class_Name) const {

        Instance out;
        if (Address && !Class_Name.empty()) {
            for (Instance Child : Children())
            {
                if (!Child.Address) continue;
                if (Child.Class() == Class_Name) { out = Child; break; }
            }
        }
        return out;
    }
}

#pragma optimize("", on)
