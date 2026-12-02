#include "taggrammar_ml.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <limits>
#include <tuple>
#include <new>
#include <string>
#include <set>
#include <vector>

namespace {
struct Part { std::string text; int kind; size_t start; };
struct Entry { std::string name, shape, normalized; std::vector<Part> parts; };
std::string fold(std::string s) { for (char &c : s) if (c >= 'A' && c <= 'Z') c += 'a'-'A'; return s; }
size_t scalars(const std::string &s) { size_t n=0; for (unsigned char c : s) if ((c & 0xc0)!=0x80) ++n; return n; }
Entry parse(const tg_text &t) {
    Entry e; e.name.assign(t.data,t.length); size_t n=0;
    tg_tokenize(t.data,t.length,nullptr,0,&n); std::vector<tg_piece> p(n);
    tg_tokenize(t.data,t.length,p.data(),p.size(),&n);
    for (const auto &x:p) {
        std::string s=e.name.substr(x.offset,x.length);
        e.parts.push_back({s,x.kind,x.offset});
        if (x.kind == TG_SEPARATOR) e.shape += "S"+std::to_string(s.size())+":"+s+";";
        else { e.shape += (x.kind == TG_LETTERS ? "L" : "D") + std::to_string(scalars(s))+";"; e.normalized += fold(s); }
    }
    return e;
}
bool one_edit(const std::string &a,const std::string &b) {
    std::vector<size_t> ws(3*(b.size()+1)); size_t d=0;
    return tg_distance(a.data(),a.size(),b.data(),b.size(),1,ws.data(),ws.size(),&d)==TG_OK && d==1;
}
std::set<std::string> skeleton_grams(const std::string &name) {
    std::vector<char> bytes(name.size()+1); size_t length=0;
    if(tg_skeleton(name.data(),name.size(),bytes.data(),bytes.size(),&length)!=TG_OK) return {};
    std::vector<std::string> chars={"^","^"};
    for(size_t i=0;i<length;) { unsigned char c=static_cast<unsigned char>(bytes[i]); size_t n=c<128?1:(c<224?2:(c<240?3:4)); chars.emplace_back(bytes.data()+i,n); i+=n; }
    std::set<std::string> result; for(size_t i=2;i<chars.size();++i) result.insert(chars[i-2]+chars[i-1]+chars[i]); return result;
}
std::string shape_text(const Entry &e) {
    std::string s; for (const auto &p:e.parts) {
        if (p.kind==TG_SEPARATOR) s += p.text;
        else { s += p.kind==TG_LETTERS ? 'L':'D'; s += std::to_string(scalars(p.text)); }
    } return s;
}

std::string remove_invisible(const std::string &s) {
    static const unsigned ranges[][2] = {{0x1,0x1f}, {0x7f,0xa0}, {0xad,0xad}, {0x600,0x605}, {0x61c,0x61c}, {0x6dd,0x6dd}, {0x70f,0x70f}, {0x890,0x891}, {0x8e2,0x8e2}, {0x1680,0x1680}, {0x180e,0x180e}, {0x2000,0x200f}, {0x2028,0x202f}, {0x205f,0x2064}, {0x2066,0x206f}, {0x3000,0x3000}, {0xfeff,0xfeff}, {0xfff9,0xfffb}, {0x110bd,0x110bd}, {0x110cd,0x110cd}, {0x13430,0x1343f}, {0x1bca0,0x1bca3}, {0x1d173,0x1d17a}, {0xe0001,0xe0001}, {0xe0020,0xe007f}};
    std::string result;
    for(size_t i=0;i<s.size();) {
        unsigned char c=static_cast<unsigned char>(s[i]); size_t n=c<128?1:(c<224?2:(c<240?3:4));
        unsigned cp=n==1?c:(c & ((1u << (7-n))-1));
        for(size_t j=1;j<n;++j) cp=(cp<<6)|(static_cast<unsigned char>(s[i+j]) & 63u);
        bool omit=false; for(const auto &range:ranges) { if(cp>=range[0] && cp<=range[1]) {omit=true;break;} }
        if(!omit) result.append(s,i,n); i+=n;
    }
    return result;
}
std::string trim(const std::string &s) { size_t a=0,b=s.size(); while(a<b && (s[a]==' ' || s[a]=='\t' || s[a]=='\r' || s[a]=='\n')) ++a; while(b>a && (s[b-1]==' ' || s[b-1]=='\t' || s[b-1]=='\r' || s[b-1]=='\n')) --b; return s.substr(a,b-a); }
}
extern "C" int tg_learn_score(const tg_text *names,size_t count,tg_result *results,size_t cap,char *corrections,size_t ccap,size_t *required) {
    if (!names || !count || !results || !required || (!corrections && ccap)) return TG_INVALID;
    if (cap<count) return TG_NO_SPACE;
    try {
        std::vector<Entry> entries; entries.reserve(count);
        std::map<std::string,size_t> shapes, exact_names;
        std::map<std::string,std::map<std::string,size_t>> words, exact_words;
        std::map<std::string,size_t> family_example;
        std::map<std::string,std::vector<size_t>> family_members;
        std::map<std::pair<std::string,std::string>,size_t> distances;
        std::map<std::string,std::vector<size_t>> norm;
        std::map<std::string,size_t> grams, contexts, gram_names;
        for (size_t i=0;i<count;++i) {
            size_t n=0; if (!names[i].data || tg_tokenize(names[i].data,names[i].length,nullptr,0,&n)!=TG_NO_SPACE) return TG_INVALID;
            entries.push_back(parse(names[i])); const Entry &e=entries.back(); ++shapes[e.shape]; ++exact_names[e.name]; norm[e.normalized].push_back(i); family_example.emplace(e.shape,i); family_members[e.shape].push_back(i);
            for (size_t j=0;j<e.parts.size();++j) if(e.parts[j].kind==TG_LETTERS) { const std::string key=e.shape+"#"+std::to_string(j); ++words[key][fold(e.parts[j].text)]; ++exact_words[key][e.parts[j].text]; }
            std::string s="^^"+e.name; for(size_t j=2;j<s.size();++j) { ++grams[s.substr(j-2,3)]; ++contexts[s.substr(j-2,2)]; } for(const auto &gram:skeleton_grams(e.name)) ++gram_names[gram];
        }
        for (const auto &group:family_members) {
            size_t best=group.second.front(), best_score=0;
            for (size_t id:group.second) {
                size_t score=0; const Entry &candidate=entries[id];
                for (size_t j=0;j<candidate.parts.size();++j) if(candidate.parts[j].kind==TG_LETTERS) {
                    const std::string key=candidate.shape+"#"+std::to_string(j);
                    score += exact_words[key][candidate.parts[j].text];
                }
                if(score>best_score) { best_score=score; best=id; }
            }
            family_example[group.first]=best;
        }
        std::map<std::string,std::string> shape_display; for(const auto &e:entries) shape_display[e.shape]=shape_text(e);
        std::map<std::string,size_t> representative;
        for (const auto &group:norm) { size_t best=group.second.front(); for (size_t id:group.second) if(shapes[entries[id].shape]>shapes[entries[best].shape]) best=id; representative.emplace(group.first,best); }
        std::vector<tg_result> temp(count); std::vector<std::string> fixes(count); size_t total=0;
        for(size_t i=0;i<count;++i) {
            const Entry &e=entries[i]; tg_result r{}; r.family_example_index=family_example[e.shape]; std::string padded="^^"+e.name;
            for(size_t j=2;j<padded.size();++j) r.surprise -= std::log2((grams[padded.substr(j-2,3)]+0.1)/(contexts[padded.substr(j-2,2)]+25.6));
            r.surprise /= e.name.size();
            std::string clean=trim(e.name);
            clean=remove_invisible(clean);
            if(clean!=e.name) { r.kind=TG_WHITESPACE; fixes[i]=clean; }
            if(!r.kind && norm[e.normalized].size()>1) {
                size_t best=representative[e.normalized];
                if(best!=i) { r.kind=TG_DUPLICATE; r.confidence=.98; fixes[i]=entries[best].name; }
            }
            if(!r.kind && shapes[e.shape] < count / 2) {
                for(size_t p=0;p<e.name.size();++p) {
                    const char c=e.name[p]; const char *alts=nullptr;
                    switch(c) {case 'O':case 'o': alts="0";break; case '0':alts="O";break; case 'I':case 'i':case 'l':alts="1";break; case '1':alts="Il";break; case 'S':case 's':alts="5";break; case '5':alts="S";break; case 'B':case 'b':alts="8";break; case '8':alts="B";break; case 'Z':case 'z':alts="2";break; case '2':alts="Z";break; default:break;}
                    if(!alts) continue;
                    for(;*alts;++alts) { std::string candidate=e.name; candidate[p]=*alts; tg_text t{candidate.data(),candidate.size()}; Entry x=parse(t); auto it=shapes.find(x.shape);
                        if(it!=shapes.end() && it->second>=3 && it->second>shapes[e.shape]*2) { r.kind=TG_CONFUSABLE; r.confidence=.95; fixes[i]=candidate; break; } }
                    if(r.kind) break;
                }
            }
            if(!r.kind && shapes[e.shape]<3 && shapes[e.shape]*200<count) {
                std::string s=shape_text(e); size_t best=0; std::string target;
                for(const auto &sh:shapes) if(sh.second>=3 && sh.second>best && one_edit(s,shape_display[sh.first])) { best=sh.second; target=sh.first; }
                if(best) { r.kind=TG_RARE_SHAPE; r.family_example_index=family_example[target]; }
            }
            if(!r.kind) for(size_t j=0;j<e.parts.size();++j) {
                const Part &p=e.parts[j]; if(p.kind!=TG_LETTERS) continue; auto &v=words[e.shape+"#"+std::to_string(j)];
                const std::string key=e.shape+"#"+std::to_string(j); auto &exact=exact_words[key];
                if(exact[p.text]==1 && v[fold(p.text)]>=3) {
                    size_t best_case=0; std::string canonical;
                    for(const auto &w:exact) if(fold(w.first)==fold(p.text) && w.second>=3 && w.second>best_case) {best_case=w.second; canonical=w.first;}
                    if(best_case) { r.kind=TG_RARE_WORD; fixes[i]=e.name; fixes[i].replace(p.start,p.text.size(),canonical); break; }
                }
                if(v[fold(p.text)]!=1) continue; size_t best=0; std::string candidate;
                for(const auto &w:v) if(w.second>=3 && w.second>best && one_edit(fold(p.text),w.first)) {best=w.second; candidate=w.first;}
                if(best) { r.kind=TG_RARE_WORD; fixes[i]=e.name;
                    size_t frequency=0; std::string spelling;
                    for(const auto &word:exact) if(fold(word.first)==candidate && word.second>frequency) { frequency=word.second; spelling=word.first; }
                    fixes[i].replace(p.start,p.text.size(),spelling); break; }
            }
            /* Surprise-only candidates are ranked after every name is scored. */
            if (r.kind) {
                size_t support = shapes[e.shape];
                if (!fixes[i].empty()) { tg_text t{fixes[i].data(), fixes[i].size()}; size_t n = 0; if (tg_tokenize(t.data,t.length,nullptr,0,&n)==TG_NO_SPACE) { const auto it=shapes.find(parse(t).shape); if(it!=shapes.end()) support=it->second; } }
                const double family = static_cast<double>(support) / (support + 3.0);
                const std::string &family_shape=entries[r.family_example_index].shape;
                const auto key=std::make_pair(e.name,family_shape);
                auto cached=distances.find(key); size_t nearest=std::numeric_limits<size_t>::max()-1;
                if(cached!=distances.end()) nearest=cached->second;
                else { for(size_t id:family_members[family_shape]) { if(id==i) continue; const auto &other=entries[id].name; std::vector<size_t> workspace(3*(other.size()+1)); size_t d=0;
                    if(tg_distance(e.name.data(),e.name.size(),other.data(),other.size(),nearest,workspace.data(),workspace.size(),&d)==TG_OK && d<nearest) nearest=d; if(!nearest) break; } distances.emplace(key,nearest); }
                const double proximity = 1.0/(1.0+static_cast<double>(nearest));
                const double surprise = r.surprise / (1.0 + r.surprise);
                r.confidence = (family + proximity + surprise) / 3.0;
            }
            r.correction_offset=total; r.correction_length=fixes[i].size(); total+=fixes[i].size(); temp[i]=r;
        }
        std::vector<size_t> unusual;
        for (size_t i=0;i<count;++i) if (temp[i].kind==TG_NONE) unusual.push_back(i);
        std::stable_sort(unusual.begin(), unusual.end(), [&](size_t a,size_t b) { return temp[a].surprise>temp[b].surprise; });
        for (size_t rank=0;rank<unusual.size();++rank) {
            const size_t i=unusual[rank]; temp[i].surprise_rank=rank+1;
            bool unique=false;
            for(const auto &gram:skeleton_grams(entries[i].name)) if(gram_names[gram]==1) { unique=true; break; }
            if(!unique || shapes[entries[i].shape]>=3) continue;
            const Entry &e=entries[i]; size_t nearest=std::numeric_limits<size_t>::max()-1;
            const size_t lower=exact_names[e.name]>1 ? 0 : 1;
            for(size_t id:family_members[e.shape]) {
                if(id==i) continue; const std::string &other=entries[id].name;
                std::vector<size_t> workspace(3*(other.size()+1)); size_t d=0;
                if(tg_distance(e.name.data(),e.name.size(),other.data(),other.size(),nearest,workspace.data(),workspace.size(),&d)==TG_OK && d<nearest) nearest=d;
                if(nearest==lower) break;
            }
            const double family=static_cast<double>(shapes[e.shape])/(shapes[e.shape]+3.0);
            temp[i].kind=TG_UNUSUAL;
            temp[i].confidence=(family+1.0/(1.0+static_cast<double>(nearest))+temp[i].surprise/(1.0+temp[i].surprise))/3.0;
        }
        *required=total; if(total>ccap) return TG_NO_SPACE;
        for(size_t i=0;i<count;++i) { results[i]=temp[i]; if(!fixes[i].empty()) std::memcpy(corrections+temp[i].correction_offset,fixes[i].data(),fixes[i].size()); }
        return TG_OK;
    } catch(...) { return 3; }
}

namespace {
std::string digit_key(const std::string &name) {
    std::string key;
    for (size_t i=0;i<name.size();) {
        if (name[i]<'0' || name[i]>'9') { ++i; continue; }
        size_t start=i; while (i<name.size() && name[i]>='0' && name[i]<='9') ++i;
        while (start+1<i && name[start]=='0') ++start;
        key.append(name,start,i-start); key+=';';
    }
    return key;
}
std::string match_key(const Entry &e) {
    std::string key; bool first=true;
    for (const auto &p:e.parts) {
        if(p.kind==TG_DIGITS) { size_t z=p.text.find_first_not_of('0'); key += "D"+(z==std::string::npos ? std::string("0") : p.text.substr(z))+";"; }
        else if(p.kind==TG_LETTERS) { if(first) first=false; else key += "L"+fold(p.text)+";"; }
    }
    return key;
}
}
extern "C" int tg_match(const tg_text *old_names,size_t old_count,const tg_text *new_names,size_t new_count,tg_match_result *results,size_t capacity) {
    if ((!old_names && old_count) || (!new_names && new_count) || (!results && old_count)) return TG_INVALID;
    if (old_count>static_cast<size_t>(PTRDIFF_MAX) || new_count>static_cast<size_t>(PTRDIFF_MAX)) return TG_INVALID;
    if (capacity<old_count) return TG_NO_SPACE;
    try {
        std::vector<Entry> a,b; std::map<std::string,std::vector<size_t>> index;
        for(size_t side=0;side<2;++side) { const tg_text *items=side?new_names:old_names; size_t count=side?new_count:old_count;
            for(size_t i=0;i<count;++i) { size_t n=0; if(!items[i].data || tg_tokenize(items[i].data,items[i].length,nullptr,0,&n)!=TG_NO_SPACE) return TG_INVALID;
                if(side) { b.push_back(parse(items[i])); index[match_key(b.back())].push_back(i); } else a.push_back(parse(items[i]));
            }
        }
        using Rule=std::pair<std::string,std::string>;
        std::map<std::pair<size_t,Rule>,size_t> votes;
        for(const auto &old:a) { auto it=index.find(match_key(old)); if(it==index.end()) continue;
            for(size_t j:it->second) { const auto &neu=b[j]; if(old.parts.size()!=neu.parts.size()) continue;
                size_t distance=0; std::vector<size_t> workspace(3*(neu.name.size()+1));
                if(tg_distance(old.name.data(),old.name.size(),neu.name.data(),neu.name.size(),std::max(old.name.size(),neu.name.size()),workspace.data(),workspace.size(),&distance)!=TG_OK) return TG_INTERNAL;
                if(distance>std::max(scalars(old.name),scalars(neu.name))/2) continue;
                bool compatible=true; for(size_t k=0;k<old.parts.size();++k) if(old.parts[k].kind!=neu.parts[k].kind) compatible=false;
                if(!compatible) continue;
                for(size_t k=0;k<old.parts.size();++k) { const auto &x=old.parts[k]; const auto &y=neu.parts[k];
                    std::string from=x.kind==TG_DIGITS?std::to_string(x.text.size()):x.text;
                    std::string to=y.kind==TG_DIGITS?std::to_string(y.text.size()):y.text;
                    ++votes[{k,{from,to}}];
                }
            }
        }
        std::map<std::pair<size_t,std::string>,std::pair<std::string,size_t>> rules;
        for(const auto &v:votes) { auto key=std::make_pair(v.first.first,v.first.second.first); auto &best=rules[key]; if(v.second>best.second) best={v.first.second.second,v.second}; }
        std::vector<std::string> rewritten;
        for(const auto &e:a) { std::string s; for(size_t k=0;k<e.parts.size();++k) { const auto &p=e.parts[k];
            std::string lookup=p.kind==TG_DIGITS?std::to_string(p.text.size()):p.text; auto it=rules.find({k,lookup});
            if(it==rules.end()) s+=p.text; else if(p.kind!=TG_DIGITS) s+=it->second.first; else { size_t width=static_cast<size_t>(std::stoull(it->second.first)); size_t q=p.text.find_first_not_of('0'); std::string num=q==std::string::npos?"0":p.text.substr(q); if(width>num.size()) s.append(width-num.size(),'0'); s+=num; }
        } rewritten.push_back(s); }
        // Non-exact proposals must meet this minimum similarity.
        constexpr double minimum_match_confidence = 0.6;
        struct Candidate { double score; size_t old_i,new_i; }; std::vector<Candidate> candidates;
        std::map<std::string,size_t> rewritten_count, new_name_count;
        std::map<std::string,std::vector<size_t>> digit_index;
        for (const auto &name:rewritten) ++rewritten_count[name];
        for (size_t j=0;j<b.size();++j) { ++new_name_count[b[j].name]; digit_index[digit_key(b[j].name)].push_back(j); }
        for(size_t i=0;i<old_count;++i) for(size_t j:digit_index[digit_key(rewritten[i])]) { const auto &x=rewritten[i]; const auto &y=b[j].name; size_t d=0; std::vector<size_t> ws(3*(y.size()+1));
            if(tg_distance(x.data(),x.size(),y.data(),y.size(),std::max(x.size(),y.size()),ws.data(),ws.size(),&d)!=TG_OK) return TG_INTERNAL;
            double score=1.0-static_cast<double>(d)/static_cast<double>(std::max(scalars(x),scalars(y)));
            if(score>=minimum_match_confidence) candidates.push_back({score,i,j});
        }
        std::sort(candidates.begin(),candidates.end(),[](const Candidate &x,const Candidate &y){ if(x.score!=y.score) return x.score>y.score; return std::tie(x.old_i,x.new_i)<std::tie(y.old_i,y.new_i); });
        std::vector<tg_match_result> out(old_count,{-1,0.0,1}); std::vector<bool> taken(new_count,false);
        for(const auto &c:candidates) { if(out[c.old_i].partner!=-1 || taken[c.new_i]) continue;
            bool unique_exact = rewritten[c.old_i] == b[c.new_i].name && new_name_count[b[c.new_i].name] == 1 && rewritten_count[rewritten[c.old_i]] == 1;
            out[c.old_i]={static_cast<ptrdiff_t>(c.new_i),c.score,unique_exact ? 0 : 1}; taken[c.new_i]=true;
        }
        for(size_t i=0;i<old_count;++i) results[i]=out[i]; return TG_OK;
    } catch(...) { return TG_INTERNAL; }
}

extern "C" int tg_summarize(const tg_text *names,size_t count,tg_family *families,size_t fcap,size_t *fcount,tg_gap *gaps,size_t gcap,size_t *gcount) {
    if (!names || !count || !fcount || !gcount || (!families && fcap) || (!gaps && gcap)) return TG_INVALID;
    try {
        struct Run { uint64_t value; size_t index, offset, length; };
        std::map<std::string,tg_family> fs;
        std::map<std::pair<std::string,std::string>,std::vector<Run>> runs;
        for(size_t i=0;i<count;++i) {
            size_t n=0; if(!names[i].data || tg_tokenize(names[i].data,names[i].length,nullptr,0,&n)!=TG_NO_SPACE) return TG_INVALID;
            Entry e=parse(names[i]); auto it=fs.find(e.shape);
            if(it==fs.end()) fs.emplace(e.shape,tg_family{i,1}); else ++it->second.count;
            for(const Part &p:e.parts) if(p.kind==TG_DIGITS) {
                uint64_t v=0; bool ok=true;
                for(char c:p.text) { unsigned d=static_cast<unsigned>(c-'0'); if(v>(std::numeric_limits<uint64_t>::max()-d)/10) {ok=false; break;} v=v*10+d; }
                if(ok) runs[{e.name.substr(0,p.start),e.name.substr(p.start+p.text.size())}].push_back({v,i,p.start,p.text.size()});
            }
        }
        std::vector<tg_gap> gs;
        for(auto &kv:runs) { auto &r=kv.second; std::sort(r.begin(),r.end(),[](const Run&a,const Run&b){return std::tie(a.value,a.index)<std::tie(b.value,b.index);});
            for(size_t i=1;i<r.size();++i) if(r[i].value>r[i-1].value && r[i].value-r[i-1].value>1) gs.push_back({r[i-1].index,r[i-1].offset,r[i-1].length,r[i-1].value+1,r[i].value-1});
        }
        *fcount=fs.size(); *gcount=gs.size(); if(fcap<fs.size() || gcap<gs.size()) return TG_NO_SPACE;
        size_t i=0; for(const auto &kv:fs) families[i++]=kv.second;
        for(i=0;i<gs.size();++i) gaps[i]=gs[i];
        return TG_OK;
    } catch(...) { return 3; }
}
