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

#ifndef XBRLOIMJSON_H
#define XBRLOIMJSON_H

#include <map>
#include <set>
#include <string>
#include <vector>

struct XbrlPdfLocator
{
    int page = 0;
    int mcid = -1;
};

struct XbrlFactRecord
{
    std::string name;
    std::string concept;
    std::string label;
    std::string entity;
    std::string period;
    std::string unit;
    std::string value;
    size_t valueStart = std::string::npos;
    size_t valueEnd = std::string::npos;
    bool hasEditableValue = false;
    std::vector<XbrlPdfLocator> locators;
    // All factDimensions key/value pairs as strings (xbrl:concept, xbrl:entity,
    // xbrl:period, xbrl:unit, xbrl:language, plus any taxonomy-defined dimensions).
    std::vector<std::pair<std::string, std::string>> dimensions;
};

struct XbrlModelIndex
{
    std::map<std::string, std::string> labels;
    std::vector<std::string> cubes;
    std::vector<std::string> networks;

    // concept qname -> set of cube/network names that contain it
    std::map<std::string, std::set<std::string>> cubeConcepts;    // cube name -> concept qnames
    std::map<std::string, std::set<std::string>> networkConcepts; // network name -> concept qnames

    // Human-readable labels for cube/network names (if defined in model labels).
    std::string CubeLabel(const std::string& name) const;
    std::string NetworkLabel(const std::string& name) const;

    // Returns the count of concepts in this cube/network that have at least one fact
    // in the given concept->factIndices mapping.
    int CubeFactCount(const std::string& cubeName,
                      const std::map<std::string, std::vector<int>>& conceptFacts) const;
    int NetworkFactCount(const std::string& netName,
                         const std::map<std::string, std::vector<int>>& conceptFacts) const;

    void Clear();
};

class XbrlFactsetDocument
{
public:
    bool LoadFromFile(const CString& path, CString& errorMessage);
    bool SaveToFile(const CString& path, CString& errorMessage) const;
    bool SetFactValue(size_t factIndex, const CString& value, CString& errorMessage);
    bool IsLoaded() const { return !m_jsonText.empty(); }
    bool IsDirty() const { return m_dirty; }
    const CString& GetPath() const { return m_path; }
    const std::vector<XbrlFactRecord>& Facts() const { return m_facts; }
    void ApplyModelLabels(const XbrlModelIndex& modelIndex);

    static bool LoadModelIndexFromFile(const CString& path, XbrlModelIndex& modelIndex, CString& errorMessage);

private:
    static bool ReadUtf8File(const CString& path, std::string& content, CString& errorMessage);
    static bool WriteUtf8File(const CString& path, const std::string& content, CString& errorMessage);
    bool Parse(CString& errorMessage);

private:
    CString m_path;
    std::string m_jsonText;
    std::vector<XbrlFactRecord> m_facts;
    bool m_dirty = false;
};

#endif // XBRLOIMJSON_H
