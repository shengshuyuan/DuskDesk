// [INPUT]: 06-美人鱼双视角.png 的 1536×1024 RGBA 字节流。
// [OUTPUT]: 躯干骨骼、头部双视角网格的索引帧与心形气泡。
// [POS]: 离线烘焙鱼缸角色，设备按需展开一帧。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <vector>
#include <iterator>
using namespace std;

constexpr int W=656, H=364, N=24, S=2;
constexpr int left_px=433, right_px=561, top_px=64, bottom_px=169;
constexpr double tau=6.28318530718;
using Pixel=array<unsigned char,4>;
Pixel source[1024][1536];
struct Point { double x,y,z; };
struct Sample { float depth; Pixel color; };
Sample surface[H*S][W*S];

double smooth(double x) {
    x=clamp(x,0.,1.);
    return x*x*(3-2*x);
}

// 以腰为起点，沿脊柱积分各节的俯仰和偏航。尾鳍继承尾柄的速度。
struct Skeleton {
    Point spine[1536];
    double pitch[1536], yaw[1536], p;
    Skeleton(double phase):p(phase) {
        Point joint{970,310,0};
        for(int x=970;x>=0;--x) {
            double t=(970-x)/970.;
            double angle=.32*sin(p-4.4*t)*smooth(t*3);
            double side=.21*cos(p-3.6*t)*smooth(t*3);
            pitch[x]=angle;
            yaw[x]=side;
            spine[x]=joint;
            joint.x-=cos(angle)*cos(side);
            joint.y-=sin(angle);
            joint.z-=cos(angle)*sin(side);
        }
    }
    Point project(int x,int y) const {
        Point v{double(x),double(y),0};
        if(x<=970) {
            double r=y-310;
            double w=1-smooth((x-735)/235.)*smooth((y-285)/80.);
            if(x>335 && y<290) {
                // 披帛和长发随水流延迟。
                double cloth=smooth((290-y)/58.)*smooth((x-335)/40.);
                w*=1-cloth;
                v.y+=15*sin(p-(1050-x)*.006)*smooth((970-x)/400.)*cloth;
            }
            v.x+=w*(spine[x].x-x-r*sin(pitch[x])*cos(yaw[x]));
            v.y+=w*(spine[x].y-310+r*(cos(pitch[x])-1));
            v.z+=w*(spine[x].z-r*sin(pitch[x])*sin(yaw[x]));
        }
        // 肩关节带动前臂划水，近侧手臂向镜头外展。
        bool near=x>713 && x<1110 && y>323-.25*(x-780);
        if(near || (x>1210 && y>175)) {
            double dx=x-(near?1110:1220), dy=y-(near?213:247);
            double weight=near?smooth((x-713)/95.)*smooth((1110-x)/100.)*smooth((y-323+.25*(x-780))/85.):smooth(dx/170.);
            double a=weight*(near?.105:-.086)*sin(p-.8);
            double b=weight*(near?.29:-.18)*cos(p-.9);
            v.x+=dx*(cos(a)*cos(b)-1)-dy*sin(a);
            v.y+=dx*sin(a)+dy*(cos(a)-1);
            v.z+=dx*sin(b);
        }
        double scale=1+v.z/2400.;
        return {328+(v.x-768)*scale*.403,170+(v.y-245)*scale*.403,v.z};
    }
};

// 双视角中的同名位置。局部原点为 (1040,0) 和 (1040,519)。
// 网格依次经过发髻、眉弓、眼角、鼻尖、双唇、下巴和领口。
struct UV { double x,y; };
struct Anchor { UV side,front; };
constexpr int cols=13;
constexpr Anchor face[][cols]={
    {{{0,0},{0,0}},{{48,0},{48,0}},{{80,0},{80,0}},{{115,0},{115,0}},{{142,0},{142,0}},{{170,0},{170,0}},{{198,0},{198,0}},{{220,0},{220,0}},{{235,0},{235,0}},{{250,0},{250,0}},{{260,0},{260,0}},{{275,0},{275,0}},{{300,0},{300,0}}},
    {{{0,45},{0,45}},{{58,46},{39,45}},{{87,43},{61,40}},{{119,38},{85,38}},{{143,32},{110,32}},{{165,34},{134,30}},{{192,34},{161,29}},{{209,40},{181,35}},{{225,45},{199,43}},{{240,52},{213,52}},{{250,56},{224,55}},{{270,50},{251,48}},{{300,45},{300,45}}},
    {{{0,69},{0,69}},{{55,68},{36,68}},{{87,64},{58,65}},{{117,61},{81,63}},{{143,73},{94,77}},{{177,70},{130,73}},{{215,68},{160,78}},{{226,66},{181,70}},{{233,62},{195,62}},{{239,65},{202,59}},{{244,70},{211,63}},{{251,74},{224,70}},{{300,69},{300,69}}},
    {{{0,92},{0,92}},{{48,94},{32,94}},{{82,92},{56,92}},{{115,91},{76,95}},{{143,97},{98,99}},{{185,97},{137,103}},{{220,97},{162,110}},{{231,94},{170,104}},{{241,91},{184,98}},{{246,91},{201,92}},{{249,91},{215,85}},{{250,91},{228,84}},{{300,92},{300,92}}},
    {{{0,108},{0,108}},{{40,108},{28,108}},{{80,108},{53,108}},{{110,107},{75,110}},{{141,112},{99,116}},{{184,113},{138,118}},{{219,111},{160,122}},{{232,108},{170,118}},{{242,106},{181,114}},{{248,105},{195,111}},{{251,104},{205,105}},{{251.5,104},{224,95}},{{300,108},{300,108}}},
    {{{0,126},{0,126}},{{36,126},{26,126}},{{75,126},{49,126}},{{104,127},{73,130}},{{137,130},{103,132}},{{178,132},{136,137}},{{213,129},{159,140}},{{231,126},{177,137}},{{249,128},{202,133}},{{256,130},{209,135}},{{267,121},{218,128}},{{267.5,121},{237,119}},{{300,126},{300,126}}},
    {{{0,146},{0,146}},{{36,146},{26,146}},{{75,146},{49,146}},{{102,143},{72,141}},{{135,153},{109,161}},{{186,146},{144,150}},{{218,149},{163,153}},{{236,148},{187,155}},{{252,148},{211,152}},{{259,145},{222,147}},{{265,144},{231,143}},{{266,144},{241,139}},{{300,146},{300,146}}},
    {{{0,169},{0,169}},{{40,169},{31,169}},{{76,169},{51,169}},{{109,167},{79,169}},{{133,165},{111,173}},{{176,164},{139,169}},{{203,169},{166,169}},{{223,170},{187,175}},{{242,172},{210,177}},{{256,171},{226,175}},{{262,165},{235,169}},{{264,166},{239,161}},{{300,169},{300,169}}},
    {{{0,197},{0,197}},{{40,197},{40,197}},{{76,197},{71,197}},{{104,197},{98,197}},{{132,195},{125,195}},{{165,195},{152,196}},{{187,195},{172,195}},{{205,195},{189,195}},{{226,195},{214,195}},{{245,195},{238,195}},{{260,195},{253,195}},{{275,195},{270,195}},{{300,197},{300,197}}},
    {{{0,230},{0,230}},{{40,230},{40,230}},{{76,230},{76,230}},{{104,230},{104,230}},{{132,230},{132,230}},{{165,230},{165,230}},{{187,230},{187,230}},{{205,230},{205,230}},{{226,230},{226,230}},{{245,230},{245,230}},{{260,230},{260,230}},{{275,230},{275,230}},{{300,230},{300,230}}}
};

// 由两个正交视角解出各顶点深度。颈根固定，转动时下巴稍收。
UV yaw_vertex(Anchor a,double t) {
    double w=smooth(a.side.x/100)*smooth((300-a.side.x)/45)
             *smooth(a.side.y/42)*smooth((230-a.side.y)/58);
    constexpr double angle=.85;
    double x=a.side.x-197;
    double z=(x*cos(angle)-(a.front.x-197))/sin(angle);
    double arc=197+x*cos(angle*t)-z*sin(angle*t);
    return {a.side.x+(a.front.x-a.side.x)*t*(1-w)+(arc-a.side.x)*w,
            a.side.y+(a.front.y-a.side.y)*t+4*w*sin(t*tau/2)};
}

Pixel turned[230][300];
void turn_head(double t) {
    for(auto &row:turned) for(auto &c:row) c={};
    auto draw=[&](Anchor a,Anchor b,Anchor c) {
        UV u=yaw_vertex(a,t),v=yaw_vertex(b,t),w=yaw_vertex(c,t);
        double det=(v.x-u.x)*(w.y-u.y)-(v.y-u.y)*(w.x-u.x);
        if(det<.001) return;
        for(int y=max(0,int(min({u.y,v.y,w.y}))); y<min(230.,max({u.y,v.y,w.y})+1); y++)
        for(int x=max(0,int(min({u.x,v.x,w.x}))); x<min(300.,max({u.x,v.x,w.x})+1); x++) {
            double j=((x-u.x)*(w.y-u.y)-(y-u.y)*(w.x-u.x))/det;
            double k=((y-u.y)*(v.x-u.x)-(x-u.x)*(v.y-u.y))/det;
            double i=1-j-k;
            if(min({i,j,k})< -1e-6) continue;
            auto sample=[&](UV p,UV q,UV r,int offset) {
                return source[offset+lround(i*p.y+j*q.y+k*r.y)][1040+lround(i*p.x+j*q.x+k*r.x)];
            };
            Pixel side=sample(a.side,b.side,c.side,0);
            Pixel front=sample(a.front,b.front,c.front,519);
            // 远眼从鼻梁后露出，缩短两张眼部纹理同时可见的时间。
            double eye=smooth((i*a.front.x+j*b.front.x+k*c.front.x-194)/14)
                       *smooth((137-y)/24)*smooth((y-65)/22);
            double cheek=smooth((i*a.front.x+j*b.front.x+k*c.front.x-199)/22)*smooth((185-y)/30)*smooth((y-70)/38);
            double mix=smooth(t*(1+max(eye*1.4,cheek*2.2)))*smooth((230-y)/32.)*smooth(x/40.);
            double alpha=side[3]*(1-mix)+front[3]*mix;
            auto &out=turned[y][x];
            for(int n=0;n<3;n++)
                out[n]=lround((side[n]*side[3]*(1-mix)+front[n]*front[3]*mix)/max(1.,alpha));
            out[3]=lround(alpha);
        }
    };
    for(size_t r=1;r<size(face);r++) for(int c=1;c<cols;c++) {
        draw(face[r-1][c-1],face[r-1][c],face[r][c]);
        draw(face[r-1][c-1],face[r][c],face[r][c-1]);
    }
}

vector<Pixel> render(double p,double look) {
    if(look>0) turn_head(look);
    for(auto &row:surface) for(auto &s:row) s={-999,{}};
    Skeleton rig(p);
    for(int y=0;y<500;y++) for(int x=0;x<1536;x++) {
        Pixel c=source[y][x];
        if(look>0 && x>=1040 && x<1340 && y<230) c=turned[y][x-1040];
        if(c[3]<4) continue;
        auto v=rig.project(x,y);
        int xx=int(v.x*S), yy=int(v.y*S);
        if(xx<0 || xx>=W*S || yy<0 || yy>=H*S) continue;
        // 每个表面采样覆盖相邻子像素，避免关节伸展时露出针孔。
        for(int j=yy;j<min(yy+2,H*S);j++) for(int k=xx;k<min(xx+2,W*S);k++) {
            auto &s=surface[j][k];
            if(v.z>=s.depth) s={float(v.z),c};
        }
    }
    vector<Pixel> frame(W*H);
    for(int y=0;y<H;y++) for(int x=0;x<W;x++) {
        int sum[4]={};
        for(int j=y*S;j<(y+1)*S;j++) for(int i=x*S;i<(x+1)*S;i++) {
            auto c=surface[j][i].color;
            for(int k=0;k<3;k++) sum[k]+=c[k]*c[3];
            sum[3]+=c[3];
        }
        auto &c=frame[y*W+x];
        for(int k=0;k<3;k++) c[k]=sum[k]/max(1,sum[3]);
        c[3]=sum[3]/(S*S);
    }
    return frame;
}

vector<unsigned> palette,offsets,rows;
// 按色差最大的通道二分。零号留给透明像素。
void split(const vector<Pixel>& frame,vector<unsigned>& ids,int l,int r,int depth,vector<unsigned>& index) {
    if(l==r) return;
    if(!depth || r-l<2 || (depth==1 && l==0)) {
        unsigned sum[4]={};
        for(int i=l;i<r;i++) {
            index[ids[i]]=palette.size()%256;
            for(int k=0;k<4;k++) sum[k]+=frame[ids[i]][k];
        }
        for(auto &s:sum) s/=(r-l);
        palette.push_back((sum[3]<<24)|(sum[0]<<16)|(sum[1]<<8)|sum[2]);
        return;
    }
    int channel=0,best=-1;
    for(int k=0;k<4;k++) {
        int a=255,b=0;
        for(int i=l;i<r;i++) {
            int v=frame[ids[i]][k];
            a=min(a,v); b=max(b,v);
        }
        if(b-a>best) { best=b-a; channel=k; }
    }
    int m=(l+r)/2;
    nth_element(ids.begin()+l,ids.begin()+m,ids.begin()+r,[&](int a,int b){
        return frame[a][channel]<frame[b][channel];
    });
    split(frame,ids,l,m,depth-1,index);
    split(frame,ids,m,r,depth-1,index);
}

void encode(const vector<Pixel>& frame) {
    vector<unsigned> ids,index(W*H);
    // 肩背不随摆尾移动，只编码一份。头部和四肢分开存储。
    int layer=offsets.size()<N ? 0 : offsets.size()==N ? 1 : 2;
    for(int i=0;i<W*H;i++) {
        int x=i%W, y=i/W;
        bool head=x>=left_px && x<right_px && y>=top_px && y<bottom_px;
        bool torso=(x>=412 && x<510 && y<186) || (x>=468 && x<510 && y<216);
        if(frame[i][3]>12 && layer==(head?2:torso?1:0)) ids.push_back(i);
    }
    offsets.push_back(rows.size());
    // 零号索引跳过透明间隙。转头帧只保存头部。
    int base=palette.size();
    palette.push_back(0);
    split(frame,ids,0,ids.size(),8,index);
    if(palette.size()!=base+256) abort();
    // 每个连续区段保存起点、长度和像素。零长度结束。
    for(int i=0;i<W*H;) {
        if(!index[i]) { i++; continue; }
        int start=i, end=i+1;
        while(i<W*H && i-start<255 && i-end<4) {
            if(index[i]) end=i+1;
            i++;
        }
        rows.insert(rows.end(),{unsigned(start&255),unsigned((start>>8)&255),unsigned(start>>16),unsigned(end-start)});
        rows.insert(rows.end(),index.begin()+start,index.begin()+end);
    }
    rows.insert(rows.end(),{0,0,0,0});
}

void dump(const char *name,const vector<unsigned>& data,int bits) {
    printf("static const uint%d_t mer_%s[] = {\n",bits,name);
    int col=0;
    for(unsigned v:data) {
        printf("%u,",v);
        if(++col==(bits==32?350:1750)) { puts(""); col=0; }
    }
    puts("\n};");
}

int main() {
    if(fread(source,1,sizeof(source),stdin)!=sizeof(source)) return 1;
    for(int i=0;i<N;i++) encode(render(tau*i/N,0));
    // 头部不随摆尾变化，转回侧脸时倒序复用。
    encode(render(0,0));
    constexpr int steps=20;
    for(int i=0;i<=steps;i++) encode(render(0,double(i)/steps));
    puts("// [INPUT]: tools/gen_dusk_mermaid.cpp\n// [OUTPUT]: 游动与转头索引帧。\n// [POS]: 鱼缸只读图集。\n// [PROTOCOL]: Update this header on change, then check AGENTS.md");
    printf("enum { MER_W=%d, MER_H=%d, MER_N=%d, MER_STEPS=%d };\n",W,H,N,steps);

    printf("enum { MER_LEFT=%d, MER_RIGHT=%d, MER_TOP=%d, MER_BOTTOM=%d };\n",
           left_px,right_px,top_px,bottom_px);
    dump("offset",offsets,32);
    dump("palette",palette,32);
    dump("rows",rows,8);
    vector<unsigned> heart;
    for(int y=0;y<24;y++) for(int x=0;x<24;x++) {
        double u=(x-11.5)/10.,v=(12.-y)/10.;
        double r=hypot(u,v-.53*pow(abs(u),.67));
        double light=exp(-90*(pow(u+.54,2)+pow(v-.45,2)));
        double edge=exp(-140*pow(r-.86,2));
        unsigned alpha=clamp((.27+edge*.66+light)*smooth((1-r)*9),0.,1.)*255;
        unsigned g=124+min(1.,edge*.75+light)*131;
        heart.push_back((alpha<<24)|0xff00cd|(g<<8));
    }
    dump("bubble",heart,32);
    fprintf(stderr,"%zu bytes\n",rows.size()+palette.size()*4);
}
