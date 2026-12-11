#include <cctype>
#include <cerrno>
#include <climits>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <sys/wait.h>
#include <unistd.h>
#include <ctime>
#include <utility>
#include "support_notice.hpp"
#include <vector>

namespace {
struct Token {
    enum class Kind { Number, String, Character, Variable, Symbol } kind;
    std::string text;
    double number = 0;
    long long integer = 0;
    bool opcode = false;
    int line = 1, column = 1;
};
std::string c_quote(const std::string &s) {
    std::string out = "\"";
    for (unsigned char c : s) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case '"': out += "\\\""; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            case '\0': out += "\\000"; break;
            default:
                if (c < 32 || c >= 127) {
                    const char d[] = "01234567";
                    out += '\\'; out += d[(c >> 6) & 7]; out += d[(c >> 3) & 7]; out += d[c & 7];
                } else out += static_cast<char>(c);
        }
    }
    return out + "\"";
}
class Lexer {
public:
    explicit Lexer(const std::string &s) : source(s) {}
    std::vector<Token> run() {
        std::vector<Token> out;
        while (!eof()) {
            if (std::isspace(static_cast<unsigned char>(peek()))) { advance(); continue; }
            if (peek() == '#') { while (!eof() && peek() != '\n') advance(); continue; }
            int line = ln, col = column;
            if (peek() == '"') { out.push_back(string_token(line,col)); continue; }
            if (peek() == '\'') { out.push_back(char_token(line,col)); continue; }
            if (std::isdigit(static_cast<unsigned char>(peek()))) { out.push_back(number_token(line,col)); continue; }
            if (peek() == '|' && std::isdigit(static_cast<unsigned char>(peek(1)))) {
                advance(); std::string n;
                while (std::isdigit(static_cast<unsigned char>(peek()))) n += advance();
                Token t{Token::Kind::Variable,n}; t.integer=std::stoll(n); t.line=line; t.column=col; out.push_back(t); continue;
            }
            Token t{Token::Kind::Symbol,std::string(1,advance())}; t.line=line; t.column=col; out.push_back(t);
        }
        return out;
    }
private:
    bool eof() const { return pos >= source.size(); }
    char peek(size_t n=0) const { return pos+n < source.size() ? source[pos+n] : '\0'; }
    char advance() {
        if (eof()) return '\0';
        char c=source[pos++]; if(c=='\n'){++ln;column=1;}else ++column; return c;
    }
    Token string_token(int line,int col) {
        advance(); std::string s;
        while(!eof() && peek()!='"') {
            char c=advance();
            if(c!='\\'){s+=c;continue;}
            if(eof()) throw std::runtime_error("unterminated string escape at line "+std::to_string(line));
            char e=advance();
            switch(e) {
                case 'n':s+='\n';break; case 'r':s+='\r';break; case 't':s+='\t';break;
                case 'b':s+='\b';break; case 'f':s+='\f';break; case 'v':s+='\v';break;
                case 'a':s+='\a';break; case '\\':s+='\\';break; case '"':s+='"';break;
                case '\'':s+='\'';break; case '0':s+='\0';break;
                case 'x': {
                    int v=0,n=0;
                    while(n<2 && std::isxdigit(static_cast<unsigned char>(peek()))) {
                        char h=advance(); v=v*16+(h>='0'&&h<='9'?h-'0':std::tolower(static_cast<unsigned char>(h))-'a'+10); ++n;
                    }
                    if(!n) throw std::runtime_error("empty hex escape at line "+std::to_string(line));
                    s+=static_cast<char>(v); break;
                }
                default:
                    if(e>='0'&&e<='7'){int v=e-'0';for(int i=0;i<2&&peek()>='0'&&peek()<='7';++i)v=v*8+advance()-'0';s+=static_cast<char>(v);}
                    else throw std::runtime_error("unsupported escape at line "+std::to_string(line));
            }
        }
        if(eof()) throw std::runtime_error("unterminated string at line "+std::to_string(line));
        advance(); Token t{Token::Kind::String,s}; t.line=line;t.column=col;return t;
    }
    Token char_token(int line,int col) {
        advance(); if(eof()) throw std::runtime_error("unterminated character literal at line "+std::to_string(line));
        unsigned char v=static_cast<unsigned char>(advance());
        if(v=='\\') {
            if(eof()) throw std::runtime_error("unterminated character escape at line "+std::to_string(line));
            char e=advance();
            switch(e){case 'n':v='\n';break;case 'r':v='\r';break;case 't':v='\t';break;case '\\':v='\\';break;case '\'':v='\'';break;case '"':v='"';break;case '0':v=0;break;default:throw std::runtime_error("unsupported character escape at line "+std::to_string(line));}
        }
        if(peek()!='\'') throw std::runtime_error("character literal must contain one character at line "+std::to_string(line));
        advance(); Token t{Token::Kind::Character,std::string(1,static_cast<char>(v))};t.integer=v;t.line=line;t.column=col;return t;
    }
    Token number_token(int line,int col) {
        std::string s;
        while(!eof() && (std::isalnum(static_cast<unsigned char>(peek()))||peek()=='.'||
              ((peek()=='+'||peek()=='-')&&!s.empty()&&(s.back()=='e'||s.back()=='E')))) s+=advance();

        auto valid_suffix = [](const std::string &x) {
            return x.empty() || x=="u" || x=="U" || x=="l" || x=="L" ||
                x=="ll" || x=="LL" || x=="ul" || x=="uL" || x=="ull" || x=="uLL" ||
                x=="UL" || x=="Ul" || x=="Ull" || x=="ULL" ||
                x=="lu" || x=="lU" || x=="Lu" || x=="LU" ||
                x=="llu" || x=="llU" || x=="LLu" || x=="LLU";
        };
        const bool hex = s.size()>2 && s[0]=='0' && (s[1]=='x'||s[1]=='X');
        const bool binary = s.size()>2 && s[0]=='0' && (s[1]=='b'||s[1]=='B');
        long long iv=0;
        double dv=0;
        bool fp=false;
        std::string suffix;
        if(binary) {
            size_t end=2;
            while(end<s.size()&&(s[end]=='0'||s[end]=='1')) ++end;
            if(end==2) throw std::runtime_error("invalid binary literal at line "+std::to_string(line));
            suffix=s.substr(end);
            if(!valid_suffix(suffix)) throw std::runtime_error("invalid binary literal at line "+std::to_string(line));
            for(size_t i=2;i<end;++i) {
                if(iv > (LLONG_MAX - (s[i]-'0')) / 2)
                    throw std::runtime_error("integer literal out of range at line "+std::to_string(line));
                iv=iv*2+s[i]-'0';
            }
            dv=static_cast<double>(iv);
        } else if(hex) {
            char *parsed=nullptr;
            errno=0;
            iv=std::strtoll(s.c_str(),&parsed,0);
            if(parsed==s.c_str()+2) throw std::runtime_error("invalid hexadecimal literal at line "+std::to_string(line));
            suffix=s.substr(static_cast<size_t>(parsed-s.c_str()));
            if(!valid_suffix(suffix)) throw std::runtime_error("invalid integer suffix at line "+std::to_string(line));
            if(errno==ERANGE) throw std::runtime_error("integer literal out of range at line "+std::to_string(line));
            dv=static_cast<double>(iv);
        } else {
            fp=s.find('.')!=std::string::npos||s.find('e')!=std::string::npos||s.find('E')!=std::string::npos;
            std::string n=s;
            if(!fp) {
                size_t suffix_start=n.size();
                while(suffix_start>0&&std::isalpha(static_cast<unsigned char>(n[suffix_start-1]))) --suffix_start;
                suffix=n.substr(suffix_start);
                if(!valid_suffix(suffix)) throw std::runtime_error("invalid integer suffix at line "+std::to_string(line));
                n.resize(suffix_start);
            }
            if(fp) {
                char *parsed=nullptr;
                dv=std::strtod(n.c_str(),&parsed);
                if(!parsed||parsed==n.c_str()||*parsed) throw std::runtime_error("invalid number at line "+std::to_string(line));
                if(!std::isfinite(dv)) throw std::runtime_error("number out of range at line "+std::to_string(line));
                // Floating-point literals are not opcode/integer tokens. Avoid converting
                // large finite doubles to long long, which can be undefined/out-of-range.
                iv=0;
            } else {
                char *parsed=nullptr;
                errno=0;
                iv=std::strtoll(n.c_str(),&parsed,0);
                if(!parsed||parsed==n.c_str()||*parsed) throw std::runtime_error("invalid integer at line "+std::to_string(line));
                if(errno==ERANGE) throw std::runtime_error("integer literal out of range at line "+std::to_string(line));
                dv=static_cast<double>(iv);
            }
        }
        Token t{Token::Kind::Number,s};
        t.number=dv;t.integer=iv;
        t.opcode=!hex&&!binary&&!fp&&suffix.empty()&&!(s.size()>1&&s[0]=='0');
        t.line=line;t.column=col;return t;
    }
    const std::string &source; size_t pos=0; int ln=1,column=1;
};
void binary(std::ostringstream &o,const char *op){o<<"{ double b=pop_value(), a=pop_value(); push_value(a "<<op<<" b); }\n";}
bool reserved_opcode(long long n) {
    switch(n) {
        case 20: case 28: case 30: case 50: case 51: case 52: case 53: return true;
        default: return (n >= 10 && n <= 19) || (n >= 21 && n <= 27) ||
                       n == 29 || (n >= 31 && n <= 49);
    }
}
bool opcode(std::ostringstream &o,long long n) {
    switch(n) {
        case 10:binary(o,"<");break;case 11:binary(o,">");break;case 12:binary(o,"==");break;case 13:binary(o,"!=");break;
        case 14:binary(o,"<=");break;case 15:binary(o,">=");break;
        case 16:o<<"{ double a=pop_value(); push_value(a); push_value(a); }\n";break;
        case 17:o<<"{ double b=pop_value(),a=pop_value(); push_value(b); push_value(a); }\n";break;
        case 18:o<<"(void)pop_value();\n";break;
        case 19:o<<"{ double b=pop_value(),a=pop_value(); push_value(a!=0||b!=0); }\n";break;
        case 21:o<<"push_value(fabs(pop_value()));\n";break;
        case 22:o<<"{double a=pop_value();if(a<0)fail_runtime(\"sqrt of negative value\");push_value(sqrt(a));}\n";break;
        case 23:o<<"push_value(floor(pop_value()));\n";break;case 24:o<<"push_value(ceil(pop_value()));\n";break;case 25:o<<"push_value(-pop_value());\n";break;
        case 26:o<<"{double b=pop_value(),a=pop_value();push_value(a<b?a:b);}\n";break;
        case 27:o<<"{double b=pop_value(),a=pop_value();push_value(a>b?a:b);}\n";break;
        case 29:o<<"{double b=pop_value(),a=pop_value();push_value(pow(a,b));}\n";break;
        case 31:o<<"push_value(log(pop_value()));\n";break;case 32:o<<"push_value(log10(pop_value()));\n";break;
        case 33:o<<"push_value(sin(pop_value()));\n";break;case 34:o<<"push_value(cos(pop_value()));\n";break;case 35:o<<"push_value(tan(pop_value()));\n";break;
        case 36:o<<"push_value(round(pop_value()));\n";break;case 37:o<<"push_value(trunc(pop_value()));\n";break;
        case 38:o<<"{int32_t b=checked_i32(pop_value()),a=checked_i32(pop_value());if(!b)fail_runtime(\"integer remainder by zero\");if(a==INT32_MIN&&b==-1)fail_runtime(\"integer remainder overflow\");push_value(a%b);}\n";break;
        case 39:o<<"{double b=pop_value(),a=pop_value();push_value(a!=0&&b!=0);}\n";break;
        case 40:o<<"{int32_t b=checked_i32(pop_value()),a=checked_i32(pop_value());push_value(bits_to_i32((uint32_t)a&(uint32_t)b));}\n";break;
        case 41:o<<"{int32_t b=checked_i32(pop_value()),a=checked_i32(pop_value());push_value(bits_to_i32((uint32_t)a|(uint32_t)b));}\n";break;
        case 42:o<<"{int32_t b=checked_i32(pop_value()),a=checked_i32(pop_value());push_value(bits_to_i32((uint32_t)a^(uint32_t)b));}\n";break;
        case 43:o<<"push_value(bits_to_i32(~(uint32_t)checked_i32(pop_value())));\n";break;
        case 44:o<<"{int32_t b=checked_i32(pop_value()),a=checked_i32(pop_value());if(b<0||b>=32)fail_runtime(\"invalid shift\");push_value(bits_to_i32((uint32_t)a<<b));}\n";break;
        case 45:o<<"{int32_t b=checked_i32(pop_value()),a=checked_i32(pop_value());if(b<0||b>=32)fail_runtime(\"invalid shift\");push_value(a>=0?(a>>b):(b==0?a:-1-((-1-a)>>b)));}\n";break;
        case 46:o<<"push_value(asin(pop_value()));\n";break;case 47:o<<"push_value(acos(pop_value()));\n";break;
        case 48:o<<"push_value(atan(pop_value()));\n";break;case 49:o<<"{double x=pop_value(),y=pop_value();push_value(atan2(y,x));}\n";break;
        case 55:o<<"{int32_t b=checked_i32(pop_value()),a=checked_i32(pop_value());if(!b)fail_runtime(\"integer division by zero\");if(a==INT32_MIN&&b==-1)fail_runtime(\"integer division overflow\");push_value(a/b);}\n";break;
        case 60:o<<"push_value((double)rand()/((double)RAND_MAX+1.0));\n";break;
        case 61:o<<"push_value((double)time(NULL));\n";break;
        case 62:o<<"exit((int)pop_value());\n";break;
        case 63:o<<"push_value((double)stack_pointer);\n";break;
        case 64:o<<"{int n=(int)pop_value();if(n<0||(size_t)n>=stack_pointer)fail_runtime(\"PICK index out of range\");push_value(stack_values[stack_pointer-1-n]);}\n";break;
        default:return false;
    }
    return true;
}
std::string compile_c(const std::vector<Token> &tokens,int stack_size,const std::string &include_base) {
    std::ostringstream body; if (tokens.empty()) {}
    // Foreign C functions: @N "header" "symbol" arity ;  declares;  $N  calls.
    // Headers ending in .c are #include "..."-d directly (user shims with
    // double parameters); everything else becomes #include <header>.
    struct ForeignDecl { std::string header, symbol; int arity; };
    std::map<int, ForeignDecl> foreign;
    size_t i = 0;
    while (i < tokens.size()) {
        const Token &t = tokens[i];
        if (t.kind == Token::Kind::Symbol && t.text == "@") {
            if (i + 5 >= tokens.size())
                throw std::runtime_error("foreign declaration needs number, header, symbol, arity, and ; at line " + std::to_string(t.line));
            const Token &num = tokens[i + 1];
            const Token &hdr = tokens[i + 2];
            const Token &sym = tokens[i + 3];
            const Token &ar = tokens[i + 4];
            const Token &semi = tokens[i + 5];
            if (num.kind != Token::Kind::Number || !num.opcode)
                throw std::runtime_error("foreign declaration number after @ at line " + std::to_string(t.line));
            if (hdr.kind != Token::Kind::String || sym.kind != Token::Kind::String ||
                ar.kind != Token::Kind::Number || semi.kind != Token::Kind::Symbol || semi.text != ";")
                throw std::runtime_error("foreign declaration must be @N \"header\" \"symbol\" arity ; at line " + std::to_string(t.line));
            int number = static_cast<int>(ar.integer);
            if (number < 0 || number > 3)
                throw std::runtime_error("foreign declaration arity must be 0-3 at line " + std::to_string(t.line));
            foreign[static_cast<int>(num.integer)] = ForeignDecl{hdr.text, sym.text, number};
            i += 6;
            continue;
        }
        i++;
    }

#define NL_THEN(c) 

    for (size_t ui = 0; ui < tokens.size(); ++ui) {
        const Token &t = tokens[ui];
        if(t.kind==Token::Kind::String) body<<"fwrite("<<c_quote(t.text)<<",1,"<<t.text.size()<<",stdout);\n";
        else if(t.kind==Token::Kind::Character) body<<"push_value("<<t.integer<<");\n";
        else if(t.kind==Token::Kind::Variable) {
            if(t.integer<0||t.integer>=100)throw std::runtime_error("variable index must be 0-99 at line "+std::to_string(t.line));
            body<<"push_value(variables["<<t.integer<<"]); \n";
        } else if(t.kind==Token::Kind::Number) {
            if(t.opcode) {
                if(opcode(body,t.integer)) continue;
                if(reserved_opcode(t.integer))
                    throw std::runtime_error("opcode "+std::to_string(t.integer)+" is not yet implemented at line "+std::to_string(t.line));
            }
            body<<"push_value("<<std::setprecision(17)<<t.number<<");\n";
        } else {
            const auto &s=t.text;
            if(s=="@"){
                // Foreign declaration: skip its five tokens here.
                ui += 5;
            } else if(s=="$"){
                if (ui + 1 >= tokens.size() || tokens[ui + 1].kind != Token::Kind::Number || !tokens[ui + 1].opcode)
                    throw std::runtime_error("foreign call needs a declaration number at line " + std::to_string(t.line));
                int fn = static_cast<int>(tokens[ui + 1].integer);
                ui++;
                auto it = foreign.find(fn);
                if (it == foreign.end())
                    throw std::runtime_error("call to undeclared foreign function " + std::to_string(fn) + " at line " + std::to_string(t.line));
                const ForeignDecl &d = it->second;
                body << "{ ";
                for (int k = d.arity - 1; k >= 0; --k) body << "double _f" << k << "=pop_value(); ";
                body << "push_value(" << d.symbol << "(";
                for (int k = 0; k < d.arity; ++k) { if (k) body << ","; body << "_f" << k; }
                body << ")); }\n";
            } else if(s=="+")binary(body,"+");else if(s=="-")binary(body,"-");else if(s=="*")binary(body,"*");
            else if(s=="/")body<<"{double b=pop_value(),a=pop_value();if(b==0)fail_runtime(\"division by zero\");push_value(a/b);}\n";
            else if(s=="%")body<<"{double b=pop_value(),a=pop_value();if(b==0)fail_runtime(\"remainder by zero\");push_value(fmod(a,b));}\n";
            else if(s=="!")body<<"push_value(pop_value()==0?1:0);\n";
            else if(s=="&")body<<"{int i=(int)pop_value();double v=pop_value();if(i<0||i>=100)fail_runtime(\"variable index out of range\");variables[i]=v;}\n";
            else if(s=="|")body<<"printf(\"%g\\n\",pop_value());\n";
            else if(s=="^")body<<"putchar((unsigned char)pop_value());\n";
            else if(s=="?")body<<"{double v=0;if(scanf(\"%lf\",&v)!=1)fail_runtime(\"numeric input failed\");push_value(v);}\n";
            else throw std::runtime_error("unsupported token '"+s+"' at line "+std::to_string(t.line)+", column "+std::to_string(t.column));
        }
    }
    std::ostringstream c;
    c<<"#include <math.h>\n#include <stdio.h>\n#include <stdlib.h>\n#include <stddef.h>\n#include <stdint.h>\n#include <time.h>\n";
    for (const auto &kv : foreign) {
        const ForeignDecl &d = kv.second;
        size_t dotc = d.header.size() >= 2 && d.header.compare(d.header.size() - 2, 2, ".c") == 0;
        bool ends_c_ = d.header.size() > 2 && d.header.substr(d.header.size() - 2) == ".c";
        if (ends_c_) {
            // User shippers ending in .c live next to the source .num file;
            // the emitted C may be written or compiled elsewhere, so the
            // include must be an absolute path resolved against the source.
            std::filesystem::path p(d.header);
            if (p.is_relative() && !include_base.empty())
                p = std::filesystem::path(include_base) / p;
            c << "#include \"" << p.string() << "\"\n";
            c << "extern double " << d.symbol << "(double";
            for (int k = 1; k < d.arity; ++k) c << ",double";
            c << ");\n";
        } else {
            c << "#include <" << d.header << ">\n";
        }
    }
    c<<"#define STACK_CAPACITY "<<stack_size<<"\nstatic double stack_values[STACK_CAPACITY];\nstatic size_t stack_pointer=0;\nstatic double variables[100]={0};\n";
    c<<"static void fail_runtime(const char *m){fprintf(stderr,\"numlang runtime error: %s\\n\",m);exit(1);}\n";
    c<<"static int32_t checked_i32(double v){if(!isfinite(v)||v<(double)INT32_MIN||v>(double)INT32_MAX)fail_runtime(\"integer conversion out of range\");return (int32_t)v;}\n";
    c<<"static int32_t bits_to_i32(uint32_t v){return v<=(uint32_t)INT32_MAX?(int32_t)v:(int32_t)((int64_t)v-INT64_C(4294967296));}\n";
    c<<"static void push_value(double v){if(stack_pointer>=STACK_CAPACITY)fail_runtime(\"stack overflow\");stack_values[stack_pointer++]=v;}\n";
    c<<"static double pop_value(void){if(!stack_pointer)fail_runtime(\"stack underflow\");return stack_values[--stack_pointer];}\n";
    c<<"int main(void){\n"<<body.str()<<"return 0;\n}\n";return c.str();
}
std::string shell_quote(const std::string &s){std::string q="'";for(char c:s){if(c=='\'')q+="'\\''";else q+=c;}return q+"'";}
std::filesystem::path make_temp(){auto base=std::filesystem::temp_directory_path();auto tick=std::chrono::steady_clock::now().time_since_epoch().count();std::random_device rd;for(int i=0;i<16;++i){auto p=base/("numlang-"+std::to_string(tick)+"-"+std::to_string(rd()));std::error_code e;if(std::filesystem::create_directory(p,e))return p;if(e&&e!=std::errc::file_exists)throw std::runtime_error(e.message());}throw std::runtime_error("cannot create temporary directory");}
struct Temp {std::filesystem::path path;~Temp(){std::error_code e;std::filesystem::remove_all(path,e);}};
int status(int s){if(s==-1)return 1;if(WIFEXITED(s))return WEXITSTATUS(s);if(WIFSIGNALED(s))return 128+WTERMSIG(s);return 1;}
}
int main(int argc,char **argv){
    if(argc<2){std::cerr<<"usage: numlangc <file.num> -o <output.c> | --run [--cc <compiler>] [--stack-size N]\n";return 1;}
    std::string input=argv[1],output,cc="cc";bool run=false;int stack_size=1000;
    for(int i=2;i<argc;++i){std::string a=argv[i];
        if(a=="-o"||a=="--output"){if(i+1>=argc){std::cerr<<"numlangc: "<<a<<" requires a path\n";return 1;}output=argv[++i];}
        else if(a=="--run")run=true;
        else if(a=="--cc"){if(i+1>=argc){std::cerr<<"numlangc: --cc requires a compiler path\n";return 1;}cc=argv[++i];}
        else if(a=="--stack-size"){if(i+1>=argc){std::cerr<<"numlangc: --stack-size requires a value\n";return 1;}try{stack_size=std::stoi(argv[++i]);}catch(...){std::cerr<<"numlangc: invalid stack size\n";return 1;}}
        else if(a=="--support"){std::cout<<"Support Numlang development:\n  Ko-fi: https://ko-fi.com/ewancroft\n  GitHub Sponsors: https://github.com/sponsors/ewanc26\n";return 0;}
        else{std::cerr<<"numlangc: unknown option "<<a<<"\n";return 1;}
    }
    if(stack_size<1||stack_size>10000000){std::cerr<<"numlangc: stack size must be between 1 and 10000000\n";return 1;}
    if(run&&!output.empty()){std::cerr<<"numlangc: choose either --run or -o/--output, not both\n";return 1;}
    if(!run&&output.empty()){std::cerr<<"numlangc: specify -o <output.c> or --run\n";return 1;}
    numlang::support::maybeShowSupportHint(std::cerr, isatty(STDOUT_FILENO) && isatty(STDERR_FILENO), numlang::support::defaultStatePath(), static_cast<long long>(std::time(nullptr)));
    std::ifstream in(input);if(!in){std::cerr<<"numlangc: cannot read source file: "<<input<<"\n";return 1;}
    std::stringstream source;source<<in.rdbuf();
    try{
        const std::string source_text=source.str();
        Lexer lexer(source_text);const auto tokens=lexer.run();const std::string include_base=std::filesystem::absolute(std::filesystem::path(input)).parent_path().string();const std::string c=compile_c(tokens,stack_size,include_base);
        if(!run){std::ofstream out(output);if(!out){std::cerr<<"numlangc: cannot create output file: "<<output<<"\n";return 1;}out<<c;if(!out){std::cerr<<"numlangc: failed writing output file\n";return 1;}return 0;}
        Temp temp{make_temp()};auto cf=(temp.path/"numlang.c").string();auto exe=(temp.path/"numlang").string();
        {std::ofstream out(cf);if(!out)throw std::runtime_error("cannot write temporary C source");out<<c;}
        int r=std::system((shell_quote(cc)+" "+shell_quote(cf)+" -o "+shell_quote(exe)+" -lm").c_str());
        if(r==-1){std::cerr<<"numlangc: cannot start host C compiler\n";return 1;}if(status(r))return status(r);
        return status(std::system(shell_quote(exe).c_str()));
    }catch(const std::exception &e){std::cerr<<"numlangc: "<<e.what()<<"\n";return 1;}
}
