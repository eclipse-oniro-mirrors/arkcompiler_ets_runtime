/*
 * Copyright (c) 2021-2024 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "ecmascript/compiler/codegen/llvm/lldb_source_merger.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <unordered_map>
#include <utility>
#include <vector>

#include "abc2program_driver.h"
#include "ecmascript/log_wrapper.h"

namespace panda::ecmascript::kungfu {
#ifdef LLDB_DEBUGGER
using LineMap = std::unordered_map<uint64_t, std::vector<std::string>>;
using LineToOffsetMap = std::unordered_map<uint64_t, std::vector<std::pair<uint64_t, uint64_t>>>;

namespace {
struct ParseState {
    uint64_t lineNow{0};
    size_t startAbc{0};
    size_t currentAbc{0};
};

void FinalizeLineOffset(ParseState &state, LineToOffsetMap &lineToOffsetMap)
{
    if (state.lineNow != 0) {
        lineToOffsetMap[state.lineNow].push_back({state.startAbc, state.currentAbc});
    }
}

void ProcessFunctionDirective(ParseState &state, LineToOffsetMap &lineToOffsetMap)
{
    FinalizeLineOffset(state, lineToOffsetMap);
    state.lineNow = 0;
    state.currentAbc = 0;
    state.startAbc = 0;
}

void ProcessLineDirective(const std::string &buffer, size_t pos, ParseState &state, LineToOffsetMap &lineToOffsetMap,
                          LineMap &lineData)
{
    size_t start = buffer.find_first_not_of("  \t");
    size_t end = buffer.find_last_not_of("  \t", pos - 1);
    std::string validContent =
        (start <= end && start != std::string::npos) ? buffer.substr(start, end - start + 1) : "";
    if (validContent.empty()) {
        return;
    }

    uint64_t lineNum = strtoull(buffer.substr(pos + 8).c_str(), nullptr, 10);
    if (lineNum >= 0xFFFFFFFF) {
        return;
    }

    if (lineNum != state.lineNow) {
        FinalizeLineOffset(state, lineToOffsetMap);
        state.lineNow = lineNum;
        state.startAbc = state.currentAbc + 1;
    }
    lineData[lineNum].emplace_back(std::move(validContent));
    state.currentAbc++;
}
} // namespace

LineMap ParseLines(std::istream &file, LineToOffsetMap &lineToOffsetMap)
{
    LineMap lineData;
    std::string buffer;
    ParseState state;

    while (std::getline(file, buffer)) {
        if (auto pos = buffer.find(".function "); pos != std::string::npos) {
            ProcessFunctionDirective(state, lineToOffsetMap);
        } else if (auto pos = buffer.find("# line: "); pos != std::string::npos) {
            ProcessLineDirective(buffer, pos, state, lineToOffsetMap, lineData);
        }
    }
    FinalizeLineOffset(state, lineToOffsetMap);
    return lineData;
}

namespace {
std::vector<std::string> ReadFileLines(std::istream &file)
{
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(file, line)) {
        lines.push_back(line);
    }
    return lines;
}

uint64_t DetermineMaxLine(uint64_t currentMaxLine, const LineMap &lineMap)
{
    uint64_t maxLine = currentMaxLine;
    for (const auto &entry : lineMap) {
        maxLine = std::max(maxLine, entry.first + 1);
    }
    return maxLine;
}

std::string BuildMergedComment(const std::vector<std::string> &segments,
                               const std::vector<std::pair<uint64_t, uint64_t>> &offsetRanges)
{
    std::string merged = "// ";
    for (const auto &s : segments) {
        merged += s + "; ";
    }
    merged += " abc func offset:";
    for (const auto &[startOffset, endOffset] : offsetRanges) {
        uint64_t normalizedEnd = (endOffset == 0) ? startOffset : endOffset;
        merged += std::to_string(startOffset) + "-" + std::to_string(normalizedEnd) + " ";
    }
    return merged;
}
} // namespace

const std::string suffix = ".merged_ts";
bool SafeMerge(const std::string &aPath, const std::string &bPath)
{
    std::ifstream abcFile(aPath);
    std::ifstream tsFile(bPath + ".ts");
    if (!abcFile.is_open() || !tsFile.is_open()) {
        return false;
    }
    LineToOffsetMap lineToOffsetMap;
    const auto lineMap = ParseLines(abcFile, lineToOffsetMap);
    std::vector<std::string> newContent = ReadFileLines(tsFile);
    if (abcFile.bad() || tsFile.bad()) {
        return false;
    }

    uint64_t maxLine = DetermineMaxLine(newContent.size(), lineMap);
    newContent.resize(maxLine);

    for (const auto &[lineNum, segments] : lineMap) {
        if (lineNum >= maxLine) {
            continue;
        }
        newContent[lineNum] += BuildMergedComment(segments, lineToOffsetMap[lineNum]);
    }

    const std::string newFilename = bPath + suffix;
    std::ofstream out(newFilename, std::ios::trunc);
    for (const auto &line : newContent) {
        out << line << "\n";
    }
    out.close();
    return !out.fail();
}

std::string GetMergedTsNameForLLDB(const std::string &name, bool isLLDBMergeTsAbc)
{
    if (!isLLDBMergeTsAbc) {
        LOG_ECMA(DEBUG) << "not merge ts and abc for lldb";
        return name;
    }

    auto abcPos = name.rfind(".abc");
    if (abcPos == std::string::npos) {
        LOG_ECMA(ERROR) << "LLDB source merge requires an abc input, got: " << name;
        return name;
    }
    auto namePrefix = name.substr(0, abcPos);
    LOG_ECMA(DEBUG) << "abc2prog merge ts and abc";
    auto abc2Program = std::make_unique<panda::abc2program::Abc2ProgramDriver>();
    bool ok = abc2Program->Run(namePrefix + ".abc", namePrefix + "-abc");
    if (!ok) {
        LOG_ECMA(ERROR) << "abc2program run failed";
        return name;
    }

    LOG_ECMA(DEBUG) << "abc2program run success";
    if (!SafeMerge(namePrefix + "-abc", namePrefix)) {
        LOG_ECMA(ERROR) << "Failed to merge LLDB source for " << name;
        return name;
    }
    return namePrefix + suffix;
}
#endif

} // namespace panda::ecmascript::kungfu
