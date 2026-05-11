// Copyright (c) 2026 Exbee Ltd. All rights reserved.
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     https://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "stdafx.h"
#include "XbrlOimJson.h"

#include <fstream>
#include <sstream>

namespace
{
    std::string Narrow(const CString& value)
    {
        CT2A converted(value, CP_UTF8);
        return std::string(converted);
    }

    CString Wide(const std::string& value)
    {
        CA2T converted(value.c_str(), CP_UTF8);
        return CString(converted);
    }

    bool IsEscaped(const std::string& text, size_t pos)
    {
        size_t slashCount = 0;
        while (pos > slashCount && text[pos - slashCount - 1] == '\\')
        {
            ++slashCount;
        }
        return (slashCount % 2) == 1;
    }

    size_t FindStringEnd(const std::string& text, size_t startQuote)
    {
        for (size_t i = startQuote + 1; i < text.size(); ++i)
        {
            if (text[i] == '"' && !IsEscaped(text, i))
            {
                return i;
            }
        }
        return std::string::npos;
    }

    std::string JsonUnescape(const std::string& value)
    {
        std::string out;
        out.reserve(value.size());
        for (size_t i = 0; i < value.size(); ++i)
        {
            if (value[i] != '\\' || i + 1 >= value.size())
            {
                out.push_back(value[i]);
                continue;
            }

            const char esc = value[++i];
            switch (esc)
            {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            default:
                out.push_back('\\');
                out.push_back(esc);
                break;
            }
        }
        return out;
    }

    std::string JsonEscape(const std::string& value)
    {
        std::string out;
        out.reserve(value.size() + 8);
        for (const char ch : value)
        {
            switch (ch)
            {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default: out.push_back(ch); break;
            }
        }
        return out;
    }

    size_t FindMatching(const std::string& text, size_t openPos, char openCh, char closeCh)
    {
        bool inString = false;
        int depth = 0;
        for (size_t i = openPos; i < text.size(); ++i)
        {
            const char ch = text[i];
            if (ch == '"' && !IsEscaped(text, i))
            {
                inString = !inString;
            }
            if (inString)
            {
                continue;
            }
            if (ch == openCh)
            {
                ++depth;
            }
            else if (ch == closeCh)
            {
                --depth;
                if (depth == 0)
                {
                    return i;
                }
            }
        }
        return std::string::npos;
    }

    bool GetStringProperty(const std::string& objectText, const char* propertyName, std::string& value, size_t* valueStart = nullptr, size_t* valueEnd = nullptr)
    {
        const std::string key = std::string("\"") + propertyName + "\"";
        size_t keyPos = objectText.find(key);
        if (keyPos == std::string::npos)
        {
            return false;
        }

        size_t colon = objectText.find(':', keyPos + key.size());
        if (colon == std::string::npos)
        {
            return false;
        }

        size_t quote = objectText.find('"', colon + 1);
        if (quote == std::string::npos)
        {
            return false;
        }

        size_t endQuote = FindStringEnd(objectText, quote);
        if (endQuote == std::string::npos)
        {
            return false;
        }

        value = JsonUnescape(objectText.substr(quote + 1, endQuote - quote - 1));
        if (valueStart)
        {
            *valueStart = quote + 1;
        }
        if (valueEnd)
        {
            *valueEnd = endQuote;
        }
        return true;
    }

    bool GetNumberProperty(const std::string& objectText, const char* propertyName, int& value)
    {
        const std::string key = std::string("\"") + propertyName + "\"";
        size_t keyPos = objectText.find(key);
        if (keyPos == std::string::npos)
        {
            return false;
        }

        size_t colon = objectText.find(':', keyPos + key.size());
        if (colon == std::string::npos)
        {
            return false;
        }

        size_t start = objectText.find_first_of("-0123456789", colon + 1);
        if (start == std::string::npos)
        {
            return false;
        }

        size_t end = start + 1;
        while (end < objectText.size() && isdigit(static_cast<unsigned char>(objectText[end])))
        {
            ++end;
        }

        value = atoi(objectText.substr(start, end - start).c_str());
        return true;
    }

    void ParsePdfLocators(const std::string& factText, std::vector<XbrlPdfLocator>& locators)
    {
        size_t searchPos = 0;
        while ((searchPos = factText.find("\"xbrl:pdfPage\"", searchPos)) != std::string::npos)
        {
            size_t propObjStart = factText.rfind('{', searchPos);
            size_t propObjEnd = propObjStart == std::string::npos ? std::string::npos : FindMatching(factText, propObjStart, '{', '}');
            if (propObjStart == std::string::npos || propObjEnd == std::string::npos)
            {
                searchPos += 1;
                continue;
            }

            int page = 0;
            if (!GetNumberProperty(factText.substr(propObjStart, propObjEnd - propObjStart + 1), "value", page))
            {
                searchPos = propObjEnd + 1;
                continue;
            }

            size_t mcidKey = factText.find("\"xbrl:pdfMcid\"", propObjEnd + 1);
            if (mcidKey == std::string::npos)
            {
                searchPos = propObjEnd + 1;
                continue;
            }

            size_t mcidObjStart = factText.rfind('{', mcidKey);
            size_t mcidObjEnd = mcidObjStart == std::string::npos ? std::string::npos : FindMatching(factText, mcidObjStart, '{', '}');
            if (mcidObjStart == std::string::npos || mcidObjEnd == std::string::npos)
            {
                searchPos = propObjEnd + 1;
                continue;
            }

            size_t valueKey = factText.find("\"value\"", mcidKey);
            if (valueKey != std::string::npos && valueKey < mcidObjEnd)
            {
                size_t arrayStart = factText.find('[', valueKey);
                if (arrayStart != std::string::npos && arrayStart < mcidObjEnd)
                {
                    size_t arrayEnd = FindMatching(factText, arrayStart, '[', ']');
                    size_t numPos = arrayStart + 1;
                    while (arrayEnd != std::string::npos && numPos < arrayEnd)
                    {
                        numPos = factText.find_first_of("-0123456789", numPos);
                        if (numPos == std::string::npos || numPos >= arrayEnd)
                        {
                            break;
                        }
                        size_t numEnd = numPos + 1;
                        while (numEnd < arrayEnd && isdigit(static_cast<unsigned char>(factText[numEnd])))
                        {
                            ++numEnd;
                        }
                        XbrlPdfLocator locator;
                        locator.page = page;
                        locator.mcid = atoi(factText.substr(numPos, numEnd - numPos).c_str());
                        locators.push_back(locator);
                        numPos = numEnd;
                    }
                }
                else
                {
                    int mcid = -1;
                    if (GetNumberProperty(factText.substr(mcidObjStart, mcidObjEnd - mcidObjStart + 1), "value", mcid))
                    {
                        XbrlPdfLocator locator;
                        locator.page = page;
                        locator.mcid = mcid;
                        locators.push_back(locator);
                    }
                }
            }

            searchPos = mcidObjEnd + 1;
        }
    }

    bool FindNamedArray(const std::string& text, const char* arrayName, size_t& start, size_t& end)
    {
        const std::string key = std::string("\"") + arrayName + "\"";
        size_t keyPos = text.find(key);
        if (keyPos == std::string::npos)
        {
            return false;
        }
        size_t arrayStart = text.find('[', keyPos + key.size());
        if (arrayStart == std::string::npos)
        {
            return false;
        }
        size_t arrayEnd = FindMatching(text, arrayStart, '[', ']');
        if (arrayEnd == std::string::npos)
        {
            return false;
        }
        start = arrayStart;
        end = arrayEnd;
        return true;
    }

    std::string LocalName(const std::string& qname)
    {
        const size_t pos = qname.find(':');
        return pos == std::string::npos ? qname : qname.substr(pos + 1);
    }
}

void XbrlModelIndex::Clear()
{
    labels.clear();
    cubes.clear();
    networks.clear();
    cubeConcepts.clear();
    networkConcepts.clear();
}

std::string XbrlModelIndex::CubeLabel(const std::string& name) const
{
    auto it = labels.find(name);
    if (it != labels.end() && !it->second.empty()) return it->second;
    const size_t c = name.find(':');
    return c == std::string::npos ? name : name.substr(c + 1);
}

std::string XbrlModelIndex::NetworkLabel(const std::string& name) const
{
    auto it = labels.find(name);
    if (it != labels.end() && !it->second.empty()) return it->second;
    const size_t c = name.find(':');
    return c == std::string::npos ? name : name.substr(c + 1);
}

int XbrlModelIndex::CubeFactCount(const std::string& cubeName,
                                   const std::map<std::string, std::vector<int>>& conceptFacts) const
{
    auto it = cubeConcepts.find(cubeName);
    if (it == cubeConcepts.end()) return 0;
    int count = 0;
    for (const auto& concept : it->second)
    {
        if (conceptFacts.count(concept)) ++count;
    }
    return count;
}

int XbrlModelIndex::NetworkFactCount(const std::string& netName,
                                      const std::map<std::string, std::vector<int>>& conceptFacts) const
{
    auto it = networkConcepts.find(netName);
    if (it == networkConcepts.end()) return 0;
    int count = 0;
    for (const auto& concept : it->second)
    {
        if (conceptFacts.count(concept)) ++count;
    }
    return count;
}

bool XbrlFactsetDocument::ReadUtf8File(const CString& path, std::string& content, CString& errorMessage)
{
    std::ifstream file(Narrow(path), std::ios::binary);
    if (!file)
    {
        errorMessage.Format(L"Unable to open %s", path.GetString());
        return false;
    }

    std::ostringstream buffer;
    buffer << file.rdbuf();
    content = buffer.str();
    return true;
}

bool XbrlFactsetDocument::WriteUtf8File(const CString& path, const std::string& content, CString& errorMessage)
{
    std::ofstream file(Narrow(path), std::ios::binary | std::ios::trunc);
    if (!file)
    {
        errorMessage.Format(L"Unable to write %s", path.GetString());
        return false;
    }

    file.write(content.data(), static_cast<std::streamsize>(content.size()));
    return true;
}

bool XbrlFactsetDocument::LoadFromFile(const CString& path, CString& errorMessage)
{
    if (!ReadUtf8File(path, m_jsonText, errorMessage))
    {
        return false;
    }

    m_path = path;
    m_dirty = false;
    return Parse(errorMessage);
}

bool XbrlFactsetDocument::SaveToFile(const CString& path, CString& errorMessage) const
{
    return WriteUtf8File(path, m_jsonText, errorMessage);
}

bool XbrlFactsetDocument::SetFactValue(size_t factIndex, const CString& value, CString& errorMessage)
{
    if (factIndex >= m_facts.size())
    {
        errorMessage = L"No fact is selected.";
        return false;
    }

    XbrlFactRecord& fact = m_facts[factIndex];
    if (!fact.hasEditableValue || fact.valueStart == std::string::npos || fact.valueEnd == std::string::npos)
    {
        errorMessage = L"The selected fact does not have an explicit string value to edit yet.";
        return false;
    }

    const std::string encoded = JsonEscape(Narrow(value));
    m_jsonText.replace(fact.valueStart, fact.valueEnd - fact.valueStart, encoded);
    const ptrdiff_t delta = static_cast<ptrdiff_t>(encoded.size()) - static_cast<ptrdiff_t>(fact.valueEnd - fact.valueStart);
    fact.value = Narrow(value);
    fact.valueEnd = fact.valueStart + encoded.size();

    for (size_t i = factIndex + 1; i < m_facts.size(); ++i)
    {
        if (m_facts[i].valueStart != std::string::npos)
        {
            m_facts[i].valueStart = static_cast<size_t>(static_cast<ptrdiff_t>(m_facts[i].valueStart) + delta);
            m_facts[i].valueEnd = static_cast<size_t>(static_cast<ptrdiff_t>(m_facts[i].valueEnd) + delta);
        }
    }

    m_dirty = true;
    return true;
}

void XbrlFactsetDocument::ApplyModelLabels(const XbrlModelIndex& modelIndex)
{
    for (auto& fact : m_facts)
    {
        const auto it = modelIndex.labels.find(fact.concept);
        fact.label = it == modelIndex.labels.end() ? LocalName(fact.concept) : it->second;
    }
}

bool XbrlFactsetDocument::Parse(CString& errorMessage)
{
    m_facts.clear();

    size_t factsStart = 0;
    size_t factsEnd = 0;
    if (!FindNamedArray(m_jsonText, "facts", factsStart, factsEnd))
    {
        errorMessage = L"The selected JSON does not contain xbrlModel.facts.";
        return false;
    }

    size_t pos = factsStart;
    while ((pos = m_jsonText.find('{', pos)) != std::string::npos && pos < factsEnd)
    {
        const size_t factEnd = FindMatching(m_jsonText, pos, '{', '}');
        if (factEnd == std::string::npos || factEnd > factsEnd)
        {
            break;
        }

        const std::string factText = m_jsonText.substr(pos, factEnd - pos + 1);
        XbrlFactRecord fact;
        GetStringProperty(factText, "name", fact.name);

        size_t dimsPos = factText.find("\"factDimensions\"");
        if (dimsPos != std::string::npos)
        {
            const size_t dimsStart = factText.find('{', dimsPos);
            const size_t dimsEnd = dimsStart == std::string::npos ? std::string::npos : FindMatching(factText, dimsStart, '{', '}');
            if (dimsStart != std::string::npos && dimsEnd != std::string::npos)
            {
                const std::string dimsText = factText.substr(dimsStart, dimsEnd - dimsStart + 1);
                GetStringProperty(dimsText, "xbrl:concept", fact.concept);
                GetStringProperty(dimsText, "xbrl:entity", fact.entity);
                GetStringProperty(dimsText, "xbrl:period", fact.period);
                GetStringProperty(dimsText, "xbrl:unit", fact.unit);

                // Capture every "key": "value" pair inside factDimensions so the
                // UI can show user-defined dimensions in addition to the core ones.
                size_t scan = dimsStart + 1;
                while (scan < dimsEnd)
                {
                    size_t keyQuote = dimsText.find('"', scan - dimsStart);
                    if (keyQuote == std::string::npos) break;
                    size_t keyEnd = FindStringEnd(dimsText, keyQuote);
                    if (keyEnd == std::string::npos) break;
                    const std::string key = JsonUnescape(dimsText.substr(keyQuote + 1, keyEnd - keyQuote - 1));
                    size_t colon = dimsText.find(':', keyEnd + 1);
                    if (colon == std::string::npos) break;
                    size_t valStart = dimsText.find_first_not_of(" \t\r\n", colon + 1);
                    if (valStart == std::string::npos) break;
                    std::string val;
                    size_t advanceTo = std::string::npos;
                    if (dimsText[valStart] == '"')
                    {
                        size_t valEnd = FindStringEnd(dimsText, valStart);
                        if (valEnd == std::string::npos) break;
                        val = JsonUnescape(dimsText.substr(valStart + 1, valEnd - valStart - 1));
                        advanceTo = valEnd + 1;
                    }
                    else if (dimsText[valStart] == '{' || dimsText[valStart] == '[')
                    {
                        const char openCh = dimsText[valStart];
                        const char closeCh = openCh == '{' ? '}' : ']';
                        size_t valEnd = FindMatching(dimsText, valStart, openCh, closeCh);
                        if (valEnd == std::string::npos) break;
                        val = dimsText.substr(valStart, valEnd - valStart + 1);
                        advanceTo = valEnd + 1;
                    }
                    else
                    {
                        size_t valEnd = dimsText.find_first_of(",}\r\n", valStart);
                        if (valEnd == std::string::npos) break;
                        val = dimsText.substr(valStart, valEnd - valStart);
                        // trim trailing whitespace
                        while (!val.empty() && (val.back() == ' ' || val.back() == '\t')) val.pop_back();
                        advanceTo = valEnd;
                    }
                    if (!key.empty())
                    {
                        fact.dimensions.emplace_back(key, val);
                    }
                    scan = dimsStart + advanceTo;
                }
            }
        }

        size_t valueRelStart = std::string::npos;
        size_t valueRelEnd = std::string::npos;
        if (GetStringProperty(factText, "value", fact.value, &valueRelStart, &valueRelEnd))
        {
            fact.valueStart = pos + valueRelStart;
            fact.valueEnd = pos + valueRelEnd;
            fact.hasEditableValue = true;
        }

        ParsePdfLocators(factText, fact.locators);

        if (fact.name.empty())
        {
            fact.name = "fact_" + std::to_string(m_facts.size() + 1);
        }
        fact.label = LocalName(fact.concept.empty() ? fact.name : fact.concept);
        m_facts.push_back(fact);

        pos = factEnd + 1;
    }

    return true;
}

bool XbrlFactsetDocument::LoadModelIndexFromFile(const CString& path, XbrlModelIndex& modelIndex, CString& errorMessage)
{
    std::string json;
    if (!ReadUtf8File(path, json, errorMessage))
    {
        return false;
    }

    modelIndex.Clear();

    size_t labelsStart = 0;
    size_t labelsEnd = 0;
    if (FindNamedArray(json, "labels", labelsStart, labelsEnd))
    {
        size_t pos = labelsStart;
        while ((pos = json.find('{', pos)) != std::string::npos && pos < labelsEnd)
        {
            const size_t itemEnd = FindMatching(json, pos, '{', '}');
            if (itemEnd == std::string::npos || itemEnd > labelsEnd)
            {
                break;
            }
            const std::string item = json.substr(pos, itemEnd - pos + 1);
            std::string relatedName;
            std::string labelType;
            std::string value;
            if (GetStringProperty(item, "relatedName", relatedName) && GetStringProperty(item, "labelType", labelType) && GetStringProperty(item, "value", value)
                && (labelType == "xbrl:label" || labelType == "xbrl:verboseLabel") && modelIndex.labels.find(relatedName) == modelIndex.labels.end())
            {
                modelIndex.labels[relatedName] = value;
            }
            pos = itemEnd + 1;
        }
    }

    // --- Domains: build domainName -> set of concept members ---
    // Domain relationships list source/target concept qnames.
    std::map<std::string, std::set<std::string>> domainMembers;
    size_t domainsStart = 0, domainsEnd = 0;
    if (FindNamedArray(json, "domains", domainsStart, domainsEnd))
    {
        size_t pos = domainsStart;
        while ((pos = json.find('{', pos)) != std::string::npos && pos < domainsEnd)
        {
            const size_t itemEnd = FindMatching(json, pos, '{', '}');
            if (itemEnd == std::string::npos || itemEnd > domainsEnd) break;
            const std::string domObj = json.substr(pos, itemEnd - pos + 1);
            std::string domName;
            if (GetStringProperty(domObj, "name", domName))
            {
                std::set<std::string>& members = domainMembers[domName];
                size_t relStart = 0, relEnd = 0;
                if (FindNamedArray(domObj, "relationships", relStart, relEnd))
                {
                    size_t rpos = relStart;
                    while ((rpos = domObj.find('{', rpos)) != std::string::npos && rpos < relEnd)
                    {
                        const size_t rEnd = FindMatching(domObj, rpos, '{', '}');
                        if (rEnd == std::string::npos || rEnd > relEnd) break;
                        const std::string rel = domObj.substr(rpos, rEnd - rpos + 1);
                        std::string src, tgt;
                        if (GetStringProperty(rel, "source", src) && !src.empty()) members.insert(src);
                        if (GetStringProperty(rel, "target", tgt) && !tgt.empty()) members.insert(tgt);
                        rpos = rEnd + 1;
                    }
                }
            }
            pos = itemEnd + 1;
        }
    }

    // --- Cubes ---
    size_t cubesStart = 0;
    size_t cubesEnd = 0;
    if (FindNamedArray(json, "cubes", cubesStart, cubesEnd))
    {
        size_t pos = cubesStart;
        while ((pos = json.find('{', pos)) != std::string::npos && pos < cubesEnd)
        {
            const size_t itemEnd = FindMatching(json, pos, '{', '}');
            if (itemEnd == std::string::npos || itemEnd > cubesEnd)
            {
                break;
            }
            const std::string cubeObj = json.substr(pos, itemEnd - pos + 1);
            std::string name;
            if (GetStringProperty(cubeObj, "name", name))
            {
                modelIndex.cubes.push_back(name);
                std::set<std::string>& concepts = modelIndex.cubeConcepts[name];

                // cubeDimensions array â€” look for xbrl:concept dimension's domainName
                size_t dimsStart = 0, dimsEnd = 0;
                if (FindNamedArray(cubeObj, "cubeDimensions", dimsStart, dimsEnd))
                {
                    size_t dpos = dimsStart;
                    while ((dpos = cubeObj.find('{', dpos)) != std::string::npos && dpos < dimsEnd)
                    {
                        const size_t dEnd = FindMatching(cubeObj, dpos, '{', '}');
                        if (dEnd == std::string::npos || dEnd > dimsEnd) break;
                        const std::string dim = cubeObj.substr(dpos, dEnd - dpos + 1);
                        std::string dimName, domName;
                        if (GetStringProperty(dim, "dimensionName", dimName) && dimName == "xbrl:concept"
                            && GetStringProperty(dim, "domainName", domName))
                        {
                            auto dmIt = domainMembers.find(domName);
                            if (dmIt != domainMembers.end())
                            {
                                for (const auto& c : dmIt->second) concepts.insert(c);
                            }
                        }
                        dpos = dEnd + 1;
                    }
                }
            }
            pos = itemEnd + 1;
        }
    }

    // --- Networks ---
    size_t networksStart = 0;
    size_t networksEnd = 0;
    if (FindNamedArray(json, "networks", networksStart, networksEnd))
    {
        size_t pos = networksStart;
        while ((pos = json.find('{', pos)) != std::string::npos && pos < networksEnd)
        {
            const size_t itemEnd = FindMatching(json, pos, '{', '}');
            if (itemEnd == std::string::npos || itemEnd > networksEnd)
            {
                break;
            }
            const std::string netObj = json.substr(pos, itemEnd - pos + 1);
            std::string name;
            if (GetStringProperty(netObj, "name", name))
            {
                modelIndex.networks.push_back(name);
                std::set<std::string>& concepts = modelIndex.networkConcepts[name];

                // Collect source/target concept qnames from relationships array.
                size_t relStart = 0, relEnd = 0;
                if (FindNamedArray(netObj, "relationships", relStart, relEnd))
                {
                    size_t rpos = relStart;
                    while ((rpos = netObj.find('{', rpos)) != std::string::npos && rpos < relEnd)
                    {
                        const size_t rEnd = FindMatching(netObj, rpos, '{', '}');
                        if (rEnd == std::string::npos || rEnd > relEnd) break;
                        const std::string rel = netObj.substr(rpos, rEnd - rpos + 1);
                        std::string src, tgt;
                        if (GetStringProperty(rel, "source", src) && !src.empty()) concepts.insert(src);
                        if (GetStringProperty(rel, "target", tgt) && !tgt.empty()) concepts.insert(tgt);
                        rpos = rEnd + 1;
                    }
                }
            }
            pos = itemEnd + 1;
        }
    }

    return true;
}
