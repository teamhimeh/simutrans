#pragma once
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <map>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace s3d {
// One row sets any number of properties. A more local file can replace
// one property without having to repeat the entire template.
class DisplayRule {
    friend class DisplayRules;
    std::map<std::string,std::string,std::less<>> fields;
public:
    std::string_view get(std::string_view key, std::string_view fallback={}) const {
        const auto it=fields.find(key);
        return it==fields.end()?fallback:std::string_view(it->second);
    }
    bool is(std::string_view key, std::string_view value) const {
        return get(key)==value;
    }
    bool has(std::string_view key) const {
        const auto v=get(key);
        return v=="1" || v=="true" || v=="yes" || v=="on";
    }
    int integer(std::string_view key,int fallback=0) const {
        const auto v=get(key);
        if (v.empty()) return fallback;
        int n=0;
        const auto end=v.data()+v.size();
        const auto result=std::from_chars(v.data(),end,n);
        return result.ec==std::errc() && result.ptr==end?n:fallback;
    }
    float num(std::string_view key,float fallback=0) const {
        const auto it=fields.find(key);
        if (it==fields.end() || it->second.empty()) return fallback;
        char *end=nullptr;
        const float n=std::strtof(it->second.c_str(),&end);
        return end==it->second.c_str()+it->second.size() && std::isfinite(n)?n:fallback;
    }
    unsigned color(std::string_view key,unsigned fallback=0) const {
        auto v=get(key);
        if (!v.empty() && v.front()=='#') v.remove_prefix(1);
        if (v.size()!=6) return fallback;
        unsigned n=0;
        const auto end=v.data()+v.size();
        const auto result=std::from_chars(v.data(),end,n,16);
        return result.ec==std::errc() && result.ptr==end?n:fallback;
    }
};

class DisplayRules {
    struct Entry {
        std::string pattern;
        std::vector<std::pair<std::string,std::string>> values;
    };
    struct Category {
        std::vector<Entry> entries;
        std::map<std::string,DisplayRule,std::less<>> resolved;
    };
    std::map<std::string,Category,std::less<>> categories;
    uint64_t generation=0;

    // Bytewise descriptor IDs, no regular expressions or executable code.
    static bool matches(std::string_view pat,std::string_view id) {
        if (!pat.empty() && pat.front()=='=') return pat.substr(1)==id;
        size_t p=0,i=0,star=pat.npos,retry=0;
        while (i<id.size()) {
            if (p<pat.size() && pat[p]=='*') { star=p++; retry=i; }
            else if (p<pat.size() && (pat[p]=='?' || pat[p]==id[i])) { ++p; ++i; }
            else if (star!=pat.npos) { p=star+1; i=++retry; }
            else return false;
        }
        while (p<pat.size() && pat[p]=='*') ++p;
        return p==pat.size();
    }
public:
    uint64_t revision() const { return generation; }
    void clear() { ++generation; categories.clear(); }
    unsigned read(const std::filesystem::path &path) {
        std::ifstream file(path);
        if (!file) {
            std::fprintf(stderr,"pak3d: cannot open %s\n",path.u8string().c_str());
            return 1;
        }
        ++generation;
        unsigned errors=0,lineNo=0;
        std::string line;
        while (std::getline(file,line)) {
            if (++lineNo==1 && line.compare(0,3,"\xef\xbb\xbf")==0) line.erase(0,3);
            std::istringstream in(line);
            std::string type,field;
            if (!(in>>type) || type.front()=='#') continue;
            Entry e;
            bool valid=bool(in>>std::quoted(e.pattern)) && !e.pattern.empty() && e.pattern.size()<=512;
            while (valid && (in>>std::ws) && in.peek()!=EOF && in.peek()!='#') {
                if (!(in>>std::quoted(field))) { valid=false; break; }
                const auto sep=field.find('=');
                if (sep==field.npos || !sep || sep+1>=field.size()) { valid=false; break; }
                e.values.emplace_back(field.substr(0,sep),field.substr(sep+1));
            }
            if (!valid || e.values.empty()) {
                ++errors;
                std::fprintf(stderr,"pak3d: invalid display rule %s:%u\n",path.u8string().c_str(),lineNo);
                continue;
            }
            auto &group=categories[type];
            group.resolved.clear();
            group.entries.push_back(std::move(e));
        }
        return errors;
    }
    // A pack may contain just a .rules file. Do not require an OBJ index.
    unsigned load(const std::filesystem::path &root, bool subdirs=true) {
        namespace fs=std::filesystem;
        std::error_code ec;
        std::vector<fs::path> files,dirs;
        for (fs::directory_iterator it(root,ec),end; !ec && it!=end; it.increment(ec)) {
            std::error_code ignored;
            if (it->path().extension()==".rules" && it->is_regular_file(ignored))
                files.push_back(it->path());
            else if (subdirs && it->is_directory(ignored)) dirs.push_back(it->path());
        }
        unsigned errors=ec && ec!=std::errc::no_such_file_or_directory?1u:0u;
        std::sort(files.begin(),files.end());
        std::sort(dirs.begin(),dirs.end());
        for (const auto &path:files) errors+=read(path);
        for (const auto &path:dirs) errors+=load(path,false);
        return errors;
    }
    // Lookups are made by the rendering thread. No glob matching on a hit.
    const DisplayRule &resolve(std::string_view category,std::string_view name) {
        static const DisplayRule empty;
        auto it=categories.find(category);
        if (it==categories.end()) return empty;
        auto &group=it->second;
        auto prev=group.resolved.find(name);
        if (prev!=group.resolved.end()) return prev->second;
        auto &result=group.resolved[std::string(name)];
        for (const auto &entry:group.entries) if (matches(entry.pattern,name)) {
            for (const auto &pair:entry.values) {
                if (pair.second=="~") result.fields.erase(pair.first);
                else result.fields[pair.first]=pair.second;
            }
        }
        return result;
    }
};
inline DisplayRules &displayRules() {
    static DisplayRules table;
    return table;
}
inline uint64_t rulesRevision() { return displayRules().revision(); }
inline const DisplayRule &rules(std::string_view category,std::string_view name) {
    auto &table=displayRules();
    // Standalone geometry tools run from the checkout. The game explicitly
    // configures its own resource roots before rendering the first tile.
    if (!table.revision()) {
        table.clear();
        table.load("assets/pak3d/rules",false);
    }
    return table.resolve(category,name);
}
} // namespace s3d
