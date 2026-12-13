#include "spirv_buffer_addresses.h"

#include <algorithm>
#include <initializer_list>
#include <unordered_set>

namespace
{
    // Opcodes from the SPIR-V unified specification.
    enum Op : uint16_t
    {
        Capability = 17, TypeVoid = 19, TypeBool = 20, TypeInt = 21,
        TypeVector = 23, TypeArray = 28, TypeRuntimeArray = 29, TypeStruct = 30,
        TypePointer = 32, TypeFunction = 33, Constant = 43, ConstantComposite = 44,
        ConstantNull = 46, Function = 54, FunctionParameter = 55, FunctionCall = 57,
        Load = 61, CompositeConstruct = 80, CompositeExtract = 81, CopyObject = 83,
        UConvert = 113, SConvert = 114, ConvertPtrToU = 117, ConvertUToPtr = 120,
        Bitcast = 124, IAdd = 128, ISub = 130, Select = 169, ULessThan = 176,
        ShiftRightArithmetic = 195, Phi = 245
    };

    constexpr uint32_t SpirvMagic = 0x07230203;
    constexpr uint32_t Int64Capability = 11;

    struct Instruction
    {
        Op op;
        std::span<const uint32_t> operands;
    };

    void Append(std::vector<uint32_t>& words, Op op, std::span<const uint32_t> operands)
    {
        words.push_back((static_cast<uint32_t>(operands.size() + 1) << 16) | op);
        words.insert(words.end(), operands.begin(), operands.end());
    }

    void Append(std::vector<uint32_t>& words, Op op, std::initializer_list<uint32_t> operands)
    {
        Append(words, op, std::span<const uint32_t>(operands.begin(), operands.size()));
    }
}

bool LowerSpirvBufferAddresses(std::span<const uint32_t> input, std::vector<uint32_t>& output)
{
    if (input.size() < 5 || input[0] != SpirvMagic)
        return false;

    std::vector<Instruction> instructions;
    std::unordered_set<uint32_t> wideTypes;
    uint32_t uint32 = 0;
    uint32_t boolean = 0;
    bool hasInt64 = false;
    for (size_t offset = 5; offset < input.size();)
    {
        const uint32_t word = input[offset];
        const uint32_t count = word >> 16;
        if (count == 0 || count > input.size() - offset)
            return false;

        const auto op = static_cast<Op>(word & 0xffff);
        const auto operands = input.subspan(offset + 1, count - 1);
        if (op == TypeInt && operands.size() == 3)
        {
            if (operands[1] == 64)
                wideTypes.insert(operands[0]);
            else if (operands[1] == 32 && operands[2] == 0)
                uint32 = operands[0];
        }
        else if (op == TypeBool && operands.size() == 1)
            boolean = operands[0];
        else if (op == Capability && operands.size() == 1 && operands[0] == Int64Capability)
            hasInt64 = true;

        instructions.push_back({op, operands});
        offset += count;
    }

    if (!hasInt64)
        return true;
    if (wideTypes.empty())
        return false;

    uint32_t nextId = input[3];
    if (!uint32)
        uint32 = nextId++;
    if (!boolean)
        boolean = nextId++;

    uint32_t words2 = 0;
    for (const auto& [op, p] : instructions)
    {
        if (op == TypeVector && p[1] == uint32 && p[2] == 2)
            words2 = p[0];
    }
    if (!words2)
        words2 = nextId++;

    const uint32_t zero = nextId++;
    const uint32_t one = nextId++;
    const uint32_t signShift = nextId++;

    std::unordered_set<uint32_t> wideValues;
    bool inFunctions = false;
    for (const auto& [op, p] : instructions)
    {
        if (op == Function)
            inFunctions = true;
        if (p.size() >= 2 && wideTypes.contains(p[0]) &&
            (inFunctions || op == Constant || op == ConstantNull))
            wideValues.insert(p[1]);
    }

    output.assign(input.begin(), input.begin() + 5);
    bool typesEmitted = false;
    inFunctions = false;
    for (const auto& [op, p] : instructions)
    {
        if (!typesEmitted && op >= TypeVoid && op <= TypeFunction)
        {
            Append(output, TypeInt, {uint32, 32, 0});
            Append(output, TypeBool, {boolean});
            Append(output, TypeVector, {words2, uint32, 2});
            Append(output, Constant, {uint32, zero, 0});
            Append(output, Constant, {uint32, one, 1});
            Append(output, Constant, {uint32, signShift, 31});
            typesEmitted = true;
        }

        if ((op == Capability && p[0] == Int64Capability) ||
            (op == TypeInt && (wideTypes.contains(p[0]) || p[0] == uint32)) ||
            (op == TypeBool && p[0] == boolean) ||
            (op == TypeVector && p[0] == words2))
            continue;

        if (op == Function)
            inFunctions = true;

        if (op == TypeStruct || op == TypeFunction)
        {
            std::vector<uint32_t> types(p.begin(), p.end());
            std::replace_if(types.begin() + 1, types.end(),
                [&wideTypes](uint32_t type) { return wideTypes.contains(type); }, words2);
            Append(output, op, types);
            continue;
        }
        if (op == TypePointer && wideTypes.contains(p[2]))
        {
            Append(output, op, {p[0], p[1], words2});
            continue;
        }
        if ((op == TypeArray || op == TypeRuntimeArray) && wideTypes.contains(p[1]))
            return false;

        if ((op == Bitcast || op == ConvertUToPtr || op == UConvert || op == SConvert) &&
            p.size() == 3 && wideValues.contains(p[2]))
        {
            if (op == Bitcast && wideTypes.contains(p[0]))
                Append(output, CopyObject, {words2, p[1], p[2]});
            else if (op == ConvertUToPtr)
                Append(output, Bitcast, p);
            else if (op == UConvert || op == SConvert)
            {
                const uint32_t low = nextId++;
                Append(output, CompositeExtract, {uint32, low, p[2], 0});
                Append(output, Bitcast, {p[0], p[1], low});
            }
            else
                Append(output, op, p);
            continue;
        }

        if (p.size() < 2 || !wideTypes.contains(p[0]) || (!inFunctions && op != Constant && op != ConstantNull))
        {
            Append(output, op, p);
            continue;
        }

        switch (op)
        {
        case Constant:
        {
            const uint32_t low = nextId++;
            const uint32_t high = nextId++;
            Append(output, Constant, {uint32, low, p[2]});
            Append(output, Constant, {uint32, high, p[3]});
            Append(output, ConstantComposite, {words2, p[1], low, high});
            break;
        }
        case ConstantNull:
        case Function:
        case FunctionParameter:
        case FunctionCall:
        case Load:
        case CompositeExtract:
        case CopyObject:
        case Phi:
        {
            std::vector<uint32_t> operands(p.begin(), p.end());
            operands[0] = words2;
            Append(output, op, operands);
            break;
        }
        case UConvert:
        case SConvert:
        {
            const uint32_t low = nextId++;
            uint32_t high = zero;
            Append(output, Bitcast, {uint32, low, p[2]});
            if (op == SConvert)
            {
                high = nextId++;
                Append(output, ShiftRightArithmetic, {uint32, high, low, signShift});
            }
            Append(output, CompositeConstruct, {words2, p[1], low, high});
            break;
        }
        case ConvertPtrToU:
        case Bitcast:
            Append(output, Bitcast, {words2, p[1], p[2]});
            break;
        case IAdd:
        case ISub:
        {
            const uint32_t aLo = nextId++, aHi = nextId++;
            const uint32_t bLo = nextId++, bHi = nextId++;
            const uint32_t lo = nextId++, highBeforeCarry = nextId++;
            const uint32_t carryFlag = nextId++, carry = nextId++, hi = nextId++;
            Append(output, CompositeExtract, {uint32, aLo, p[2], 0});
            Append(output, CompositeExtract, {uint32, aHi, p[2], 1});
            Append(output, CompositeExtract, {uint32, bLo, p[3], 0});
            Append(output, CompositeExtract, {uint32, bHi, p[3], 1});
            Append(output, op, {uint32, lo, aLo, bLo});
            Append(output, op, {uint32, highBeforeCarry, aHi, bHi});
            if (op == IAdd)
                Append(output, ULessThan, {boolean, carryFlag, lo, aLo});
            else
                Append(output, ULessThan, {boolean, carryFlag, aLo, bLo});
            Append(output, Select, {uint32, carry, carryFlag, one, zero});
            Append(output, op, {uint32, hi, highBeforeCarry, carry});
            Append(output, CompositeConstruct, {words2, p[1], lo, hi});
            break;
        }
        default:
            return false;
        }
    }

    output[3] = nextId;
    return true;
}
