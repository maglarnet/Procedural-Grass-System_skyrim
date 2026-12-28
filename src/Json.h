// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <charconv>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
namespace NMN::Grass::Json {
struct Value {
    enum class Kind {Null,Bool,Number,String,Array,Object} kind=Kind::Null;
    bool boolean{};double number{};std::string text;
    std::vector<Value> items;
    std::vector<std::pair<std::string,Value>> fields;
    const Value* Find(std::string_view key) const {for(const auto& [k,v]:fields)if(k==key)return &v;return nullptr;}
    bool IsNumber() const {return kind==Kind::Number;}
    bool IsString() const {return kind==Kind::String;}
    bool IsArray() const {return kind==Kind::Array;}
    bool IsObject() const {return kind==Kind::Object;}
};
class Reader {
public:
    explicit Reader(std::string_view text):text_(text) {}
    bool Read(Value& out,std::string& error) {
        if(text_.starts_with("\xEF\xBB\xBF"))at_=3;
        if(!ParseValue(out,0)) {error=error_+" at byte "+std::to_string(at_);return false;}
        Skip();
        if(at_!=text_.size()) {error="text after the JSON value at byte "+std::to_string(at_);return false;}
        return true;
    }
private:
    static constexpr unsigned kMaxDepth=32;
    std::string_view text_;std::size_t at_=0;std::string error_;
    bool Fail(const char* why) {error_=why;return false;}
    void Skip() {while(at_<text_.size()&&(text_[at_]==' '||text_[at_]=='\t'||text_[at_]=='\n'||text_[at_]=='\r'))++at_;}
    bool ParseValue(Value& out,unsigned depth) {
        if(depth>kMaxDepth)return Fail("nested too deeply");
        Skip();if(at_>=text_.size())return Fail("unexpected end");
        const char c=text_[at_];
        if(c=='{')return ParseObject(out,depth);
        if(c=='[')return ParseArray(out,depth);
        if(c=='"') {out.kind=Value::Kind::String;return ParseString(out.text);}
        if(text_.substr(at_).starts_with("true")) {at_+=4;out.kind=Value::Kind::Bool;out.boolean=true;return true;}
        if(text_.substr(at_).starts_with("false")) {at_+=5;out.kind=Value::Kind::Bool;out.boolean=false;return true;}
        if(text_.substr(at_).starts_with("null")) {at_+=4;out.kind=Value::Kind::Null;return true;}
        return ParseNumber(out);
    }
    bool ParseObject(Value& out,unsigned depth) {
        out.kind=Value::Kind::Object;++at_;Skip();
        if(at_<text_.size()&&text_[at_]=='}') {++at_;return true;}
        while(true) {
            Skip();if(at_>=text_.size()||text_[at_]!='"')return Fail("expected a key");
            std::string key;if(!ParseString(key))return false;
            Skip();if(at_>=text_.size()||text_[at_]!=':')return Fail("expected ':'");++at_;
            Value value;if(!ParseValue(value,depth+1))return false;
            out.fields.emplace_back(std::move(key),std::move(value));
            Skip();if(at_>=text_.size())return Fail("unexpected end in an object");
            if(text_[at_]==',') {++at_;continue;}
            if(text_[at_]=='}') {++at_;return true;}
            return Fail("expected ',' or '}'");
        }
    }
    bool ParseArray(Value& out,unsigned depth) {
        out.kind=Value::Kind::Array;++at_;Skip();
        if(at_<text_.size()&&text_[at_]==']') {++at_;return true;}
        while(true) {
            Value value;if(!ParseValue(value,depth+1))return false;
            out.items.push_back(std::move(value));
            Skip();if(at_>=text_.size())return Fail("unexpected end in an array");
            if(text_[at_]==',') {++at_;continue;}
            if(text_[at_]==']') {++at_;return true;}
            return Fail("expected ',' or ']'");
        }
    }
    bool ParseString(std::string& out) {
        ++at_;
        while(at_<text_.size()) {
            const char c=text_[at_++];
            if(c=='"')return true;
            if(static_cast<unsigned char>(c)<0x20)return Fail("a control character in a string");
            if(c!='\\') {out+=c;continue;}
            if(at_>=text_.size())return Fail("unexpected end in a string");
            const char e=text_[at_++];
            switch(e) {
            case '"':out+='"';break;case '\\':out+='\\';break;case '/':out+='/';break;
            case 'b':out+='\b';break;case 'f':out+='\f';break;case 'n':out+='\n';break;case 'r':out+='\r';break;case 't':out+='\t';break;
            case 'u': {
                if(at_+4>text_.size())return Fail("a short \\u escape");
                unsigned code=0;
                for(int i=0;i<4;++i) {
                    const char h=text_[at_++];code<<=4;
                    if(h>='0'&&h<='9')code|=h-'0';else if(h>='a'&&h<='f')code|=h-'a'+10;else if(h>='A'&&h<='F')code|=h-'A'+10;else return Fail("a bad \\u escape");
                }
                if(code<0x80)out+=static_cast<char>(code);
                else if(code<0x800) {out+=static_cast<char>(0xC0|(code>>6));out+=static_cast<char>(0x80|(code&0x3F));}
                else {out+=static_cast<char>(0xE0|(code>>12));out+=static_cast<char>(0x80|((code>>6)&0x3F));out+=static_cast<char>(0x80|(code&0x3F));}
                break;
            }
            default:return Fail("a bad escape");
            }
        }
        return Fail("an unterminated string");
    }
    bool ParseNumber(Value& out) {
        const std::size_t start=at_;
        if(at_<text_.size()&&text_[at_]=='-')++at_;
        if(at_>=text_.size()||!(text_[at_]>='0'&&text_[at_]<='9'))return Fail("expected a value");
        if(text_[at_]=='0')++at_;else while(at_<text_.size()&&text_[at_]>='0'&&text_[at_]<='9')++at_;
        if(at_<text_.size()&&text_[at_]=='.') {++at_;if(at_>=text_.size()||!(text_[at_]>='0'&&text_[at_]<='9'))return Fail("a digit after '.'");while(at_<text_.size()&&text_[at_]>='0'&&text_[at_]<='9')++at_;}
        if(at_<text_.size()&&(text_[at_]=='e'||text_[at_]=='E')) {
            ++at_;if(at_<text_.size()&&(text_[at_]=='+'||text_[at_]=='-'))++at_;
            if(at_>=text_.size()||!(text_[at_]>='0'&&text_[at_]<='9'))return Fail("a digit in the exponent");
            while(at_<text_.size()&&text_[at_]>='0'&&text_[at_]<='9')++at_;
        }
        const auto* first=text_.data()+start;const auto* last=text_.data()+at_;
        const auto result=std::from_chars(first,last,out.number);
        if(result.ec!=std::errc{}||result.ptr!=last)return Fail("a number out of range");
        out.kind=Value::Kind::Number;return true;
    }
};
inline bool Parse(std::string_view text,Value& out,std::string& error) {return Reader(text).Read(out,error);}
}
