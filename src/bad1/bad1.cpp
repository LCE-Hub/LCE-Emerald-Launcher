#include "bad1.hpp"
#include <algorithm>
#include <limits>
#include <stdexcept>
#include <string>
#include <zlib.h>
namespace bad1 {
namespace {
constexpr char MAGIC[4]={'B','A','D','1'};
constexpr uint16_t VERSION=3; //neo: i ran through many many versions of BAD1 and v3 was the best one so its the one thats going to be used.
constexpr uint8_t KEY=0, DELTA_SPARSE=1, DELTA_FULL=2;
constexpr uint32_t TILE_W=16, TILE_H=16; //neo: 16x16 my goat
constexpr uint32_t TILE_BYTES=(TILE_W*TILE_H)/8;
constexpr uint32_t MAX_PAYLOAD=64u*1024u*1024u;
void put_u16(std::ostream& o,uint16_t v){ o.put(char(v)); o.put(char(v>>8)); }
void put_u32(std::ostream& o,uint32_t v){ for(int i=0;i<4;i++) o.put(char(v>>(8*i))); }
void put_u64(std::ostream& o,uint64_t v){ for(int i=0;i<8;i++) o.put(char(v>>(8*i))); }
uint16_t get_u16(std::istream& i){ int a=i.get(),b=i.get(); if(a<0||b<0) throw std::runtime_error("truncated BAD1 file"); return uint16_t(a|(b<<8)); }
uint32_t get_u32(std::istream& i){ uint32_t v=0; for(int n=0;n<4;n++){int c=i.get();if(c<0)throw std::runtime_error("truncated BAD1 file");v|=uint32_t(c)<<(8*n);}return v; }
uint64_t get_u64(std::istream& i){ uint64_t v=0; for(int n=0;n<8;n++){int c=i.get();if(c<0)throw std::runtime_error("truncated BAD1 file");v|=uint64_t(c)<<(8*n);}return v; }
size_t pixel_count(const Info& i){
    uint64_t n=uint64_t(i.width)*i.height;
    if(n>std::numeric_limits<size_t>::max()) throw std::runtime_error("BAD1 frame too large for this platform");
    return static_cast<size_t>(n);
}
size_t packed_size(const Info& i){ return (pixel_count(i)+7)/8; }
uint32_t tiles_x(const Info& i){ return (i.width-1)/TILE_W+1; }
uint32_t tiles_y(const Info& i){ return (i.height-1)/TILE_H+1; }
uint64_t tile_count(const Info& i){ return uint64_t(tiles_x(i))*tiles_y(i); }
std::vector<uint8_t> pack_bits(const uint8_t* gray,const Info& info){
    const size_t pixels=pixel_count(info);
    std::vector<uint8_t> p((pixels+7)/8,0);
    for(size_t n=0;n<pixels;n++) if(gray[n]>=128) p[n>>3] |= uint8_t(1u<<(7-(n&7)));
    return p;
}
std::vector<uint8_t> zlib_compress(const std::vector<uint8_t>& src){
    if(src.size()>std::numeric_limits<uLong>::max()) throw std::runtime_error("BAD1 payload too large for zlib");
    uLongf bound=compressBound(static_cast<uLong>(src.size()));
    std::vector<uint8_t> out(static_cast<size_t>(bound));
    int rc=compress2(out.data(),&bound,src.data(),static_cast<uLong>(src.size()),Z_BEST_COMPRESSION);
    if(rc!=Z_OK) throw std::runtime_error("zlib compression failed: "+std::to_string(rc));
    out.resize(static_cast<size_t>(bound));
    return out;
}
std::vector<uint8_t> zlib_decompress(const std::vector<uint8_t>& src,size_t expected){
    if(src.size()>std::numeric_limits<uLong>::max() || expected>std::numeric_limits<uLongf>::max()) throw std::runtime_error("BAD1 payload exceeds zlib size limits");
    std::vector<uint8_t> out(expected);
    uLongf actual=static_cast<uLongf>(expected);
    int rc=uncompress(out.data(),&actual,src.data(),static_cast<uLong>(src.size()));
    if(rc!=Z_OK || actual!=expected) throw std::runtime_error("invalid or corrupt BAD1 zlib payload");
    return out;
}

void extract_tile(const std::vector<uint8_t>& packed,const Info& info,uint32_t tx,uint32_t ty,uint8_t* out){
    std::fill(out,out+TILE_BYTES,0);
    for(uint32_t y=0;y<TILE_H;y++) for(uint32_t x=0;x<TILE_W;x++){
        uint32_t px=tx*TILE_W+x, py=ty*TILE_H+y;
        if(px>=info.width||py>=info.height) continue;
        size_t bit=size_t(py)*info.width+px;
        if(packed[bit>>3]&(1u<<(7-(bit&7)))) out[y*2+(x>>3)] |= uint8_t(1u<<(7-(x&7)));
    }
}
void apply_tile(std::vector<uint8_t>& packed,const Info& info,uint32_t tx,uint32_t ty,const uint8_t* tile){
    for(uint32_t y=0;y<TILE_H;y++) for(uint32_t x=0;x<TILE_W;x++){
        uint32_t px=tx*TILE_W+x, py=ty*TILE_H+y;
        if(px>=info.width||py>=info.height) continue;
        if(tile[y*2+(x>>3)]&(1u<<(7-(x&7)))){
            size_t bit=size_t(py)*info.width+px;
            packed[bit>>3] ^= uint8_t(1u<<(7-(bit&7)));
        }
    }
}
void read_exact(std::istream& in, std::vector<uint8_t>& data){
    if(data.size()>static_cast<size_t>(std::numeric_limits<std::streamsize>::max())) throw std::runtime_error("BAD1 read too large");
    in.read(reinterpret_cast<char*>(data.data()),static_cast<std::streamsize>(data.size()));
    if(static_cast<size_t>(in.gcount())!=data.size()) throw std::runtime_error("truncated BAD1 frame payload");
}
}

Encoder::Encoder(const std::filesystem::path& path,Info info)
    :out_(path,std::ios::binary|std::ios::trunc),info_(info){
    if(!out_) throw std::runtime_error("cannot open output file");
    if(!info.width||!info.height||!info.fps_num||!info.fps_den||!info.frame_count||!info.key_interval) throw std::invalid_argument("invalid BAD1 dimensions/timing/frame count");
    (void)packed_size(info_);
    if(tile_count(info_)>UINT32_MAX) throw std::invalid_argument("too many BAD1 tiles");
    out_.write(MAGIC,4); put_u16(out_,VERSION); put_u16(out_,0);
    put_u32(out_,info.width); put_u32(out_,info.height); put_u32(out_,info.fps_num); put_u32(out_,info.fps_den);
    put_u32(out_,info.frame_count); put_u32(out_,info.key_interval); put_u64(out_,0);
    if(!out_) throw std::runtime_error("failed writing BAD1 header");
}
void Encoder::add_frame(const uint8_t* gray){
    if(finished_||written_>=info_.frame_count) throw std::runtime_error("too many BAD1 frames");
    if(!gray) throw std::invalid_argument("null frame");
    auto current=pack_bits(gray,info_);
    const bool key=(written_%info_.key_interval)==0;
    std::vector<uint8_t> raw;
    uint8_t mode=KEY;
    if(key){ raw=current; }
    else {
        std::vector<uint8_t> sparse(4,0);
        const uint64_t total=tile_count(info_);
        uint32_t changed=0;
        std::vector<uint8_t> a(TILE_BYTES),b(TILE_BYTES);
        for(uint32_t index=0;index<total;index++){
            uint32_t tx=index%tiles_x(info_), ty=index/tiles_x(info_);
            extract_tile(previous_,info_,tx,ty,a.data());
            extract_tile(current,info_,tx,ty,b.data());
            bool differs=false;
            for(size_t j=0;j<TILE_BYTES;j++){ b[j]^=a[j]; differs|=(b[j]!=0); }
            if(!differs) continue;
            sparse.insert(sparse.end(),{uint8_t(index),uint8_t(index>>8),uint8_t(index>>16),uint8_t(index>>24)});
            sparse.insert(sparse.end(),b.begin(),b.end());
            ++changed;
        }
        for(int k=0;k<4;k++) sparse[k]=uint8_t(changed>>(8*k));
        std::vector<uint8_t> full(current.size());
        for(size_t i=0;i<current.size();i++) full[i]=current[i]^previous_[i];
        if(sparse.size()<=MAX_PAYLOAD && full.size()<=MAX_PAYLOAD){
            auto sparse_z=zlib_compress(sparse);
            auto full_z=zlib_compress(full);
            if(sparse_z.size()<=full_z.size()){ raw=std::move(sparse); mode=DELTA_SPARSE; }
            else { raw=std::move(full); mode=DELTA_FULL; }
            std::vector<uint8_t> chosen = (mode==DELTA_SPARSE) ? std::move(sparse_z) : std::move(full_z);
            if(chosen.size()>MAX_PAYLOAD) throw std::runtime_error("BAD1 compressed frame payload exceeds format limit");
            uint64_t offset=static_cast<uint64_t>(out_.tellp());
            if(key) key_offsets_.push_back(offset);
            out_.put(char(mode)); put_u32(out_,static_cast<uint32_t>(raw.size())); put_u32(out_,static_cast<uint32_t>(chosen.size()));
            out_.write(reinterpret_cast<const char*>(chosen.data()),static_cast<std::streamsize>(chosen.size()));
            if(!out_) throw std::runtime_error("failed writing BAD1 frame");
            delta_payload_bytes_+=chosen.size(); previous_=std::move(current); ++written_; return;
        }
        throw std::runtime_error("BAD1 uncompressed frame payload exceeds format limit");
    }
    if(raw.size()>MAX_PAYLOAD) throw std::runtime_error("BAD1 uncompressed frame payload exceeds format limit");
    auto compressed=zlib_compress(raw);
    if(compressed.size()>MAX_PAYLOAD) throw std::runtime_error("BAD1 compressed frame payload exceeds format limit");
    uint64_t offset=static_cast<uint64_t>(out_.tellp());
    if(key) key_offsets_.push_back(offset);
    out_.put(char(KEY)); put_u32(out_,static_cast<uint32_t>(raw.size())); put_u32(out_,static_cast<uint32_t>(compressed.size()));
    out_.write(reinterpret_cast<const char*>(compressed.data()),static_cast<std::streamsize>(compressed.size()));
    if(!out_) throw std::runtime_error("failed writing BAD1 frame");
    if(key) keyframe_payload_bytes_+=compressed.size(); else delta_payload_bytes_+=compressed.size();
    previous_=std::move(current); ++written_;
}
void Encoder::finish(){
    if(finished_) return;
    if(written_!=info_.frame_count) throw std::runtime_error("frame count does not match BAD1 header");
    uint64_t index_offset=static_cast<uint64_t>(out_.tellp());
    out_.write("INDX",4); put_u32(out_,static_cast<uint32_t>(key_offsets_.size()));
    for(uint64_t off:key_offsets_) put_u64(out_,off);
    out_.seekp(32,std::ios::beg); put_u64(out_,index_offset); out_.flush();
    if(!out_) throw std::runtime_error("failed finalizing BAD1 file");
    finished_=true;
}
Encoder::~Encoder()=default;
Decoder::Decoder(const std::filesystem::path& path):in_(path,std::ios::binary){
    if(!in_) throw std::runtime_error("cannot open BAD1 file");
    char magic[4]; in_.read(magic,4);
    if(in_.gcount()!=4||!std::equal(magic,magic+4,MAGIC)) throw std::runtime_error("not a BAD1 file");
    uint16_t version=get_u16(in_); (void)get_u16(in_);
    if(version!=VERSION) throw std::runtime_error("unsupported BAD1 version (expected v3)");
    info_.width=get_u32(in_); info_.height=get_u32(in_); info_.fps_num=get_u32(in_); info_.fps_den=get_u32(in_);
    info_.frame_count=get_u32(in_); info_.key_interval=get_u32(in_); uint64_t index_offset=get_u64(in_);
    if(!info_.width||!info_.height||!info_.fps_num||!info_.fps_den||!info_.frame_count||!info_.key_interval)
        throw std::runtime_error("invalid BAD1 header");
    packed_.resize(packed_size(info_));
    if(index_offset<40 || index_offset>static_cast<uint64_t>(std::numeric_limits<std::streamoff>::max())) throw std::runtime_error("invalid BAD1 index offset");
    in_.clear(); in_.seekg(0,std::ios::end); auto end=in_.tellg();
    if(end<0||index_offset>static_cast<uint64_t>(end)||static_cast<uint64_t>(end)-index_offset<8) throw std::runtime_error("BAD1 index outside file");
    in_.seekg(static_cast<std::streamoff>(index_offset));
    char tag[4]; in_.read(tag,4); if(in_.gcount()!=4||std::string(tag,4)!="INDX") throw std::runtime_error("missing BAD1 index");
    uint32_t count=get_u32(in_);
    uint64_t expected=(uint64_t(info_.frame_count)+info_.key_interval-1)/info_.key_interval;
    if(count!=expected) throw std::runtime_error("invalid BAD1 keyframe index");
    if(uint64_t(count)*8>static_cast<uint64_t>(end)-index_offset-8) throw std::runtime_error("truncated BAD1 index");
    key_offsets_.reserve(count);
    uint64_t previous_offset=39;
    for(uint32_t n=0;n<count;n++){
        uint64_t off=get_u64(in_);
        if(off<40||off>=index_offset||off<=previous_offset) throw std::runtime_error("invalid BAD1 keyframe offset");
        key_offsets_.push_back(off); previous_offset=off;
    }
}

void Decoder::decode_record(uint32_t frame){
    int mode=in_.get(); if(mode<0) throw std::runtime_error("truncated BAD1 frame record");
    uint32_t raw_size=get_u32(in_), compressed_size=get_u32(in_);
    if(!raw_size||raw_size>MAX_PAYLOAD||!compressed_size||compressed_size>MAX_PAYLOAD) throw std::runtime_error("invalid BAD1 frame payload size");
    std::vector<uint8_t> compressed(compressed_size); read_exact(in_,compressed);
    auto raw=zlib_decompress(compressed,raw_size);
    const uint32_t key_frame=(frame/info_.key_interval)*info_.key_interval;
    if(frame==key_frame){
        if(mode!=KEY||raw.size()!=packed_.size()) throw std::runtime_error("invalid BAD1 keyframe");
        packed_=std::move(raw);
    } else {
        if(mode==DELTA_FULL){
            if(raw.size()!=packed_.size()) throw std::runtime_error("invalid BAD1 full delta length");
            for(size_t i=0;i<packed_.size();i++) packed_[i]^=raw[i];
        } else if(mode==DELTA_SPARSE){
            if(raw.size()<4) throw std::runtime_error("invalid BAD1 sparse delta");
            uint32_t count=uint32_t(raw[0])|(uint32_t(raw[1])<<8)|(uint32_t(raw[2])<<16)|(uint32_t(raw[3])<<24);
            if(uint64_t(count)*(4+TILE_BYTES)+4!=raw.size()||count>tile_count(info_)) throw std::runtime_error("invalid BAD1 sparse delta length");
            uint32_t last=0; size_t pos=4;
            for(uint32_t n=0;n<count;n++){
                uint32_t tile=uint32_t(raw[pos])|(uint32_t(raw[pos+1])<<8)|(uint32_t(raw[pos+2])<<16)|(uint32_t(raw[pos+3])<<24); pos+=4;
                if(tile>=tile_count(info_)||(n&&tile<=last)) throw std::runtime_error("invalid or unsorted BAD1 tile index");
                last=tile;
                apply_tile(packed_,info_,tile%tiles_x(info_),tile/tiles_x(info_),raw.data()+pos); pos+=TILE_BYTES;
            }
        } else throw std::runtime_error("invalid BAD1 delta record type");
    }
    decoded_frame_=frame; have_decoded_=true;
}

bool Decoder::decode_one(uint32_t frame){
    uint32_t key_frame=(frame/info_.key_interval)*info_.key_interval;
    in_.clear(); in_.seekg(static_cast<std::streamoff>(key_offsets_.at(key_frame/info_.key_interval)));
    if(!in_) throw std::runtime_error("cannot seek to BAD1 keyframe");
    have_decoded_=false;
    for(uint32_t f=key_frame;f<=frame;f++) decode_record(f);
    return true;
}
void Decoder::unpack_grayscale(std::vector<uint8_t>& out) const{
    size_t pixels=pixel_count(info_); out.resize(pixels);
    for(size_t n=0;n<pixels;n++) out[n]=(packed_[n>>3]&(1u<<(7-(n&7))))?255:0;
}
bool Decoder::seek(uint32_t n,std::vector<uint8_t>& gray){
    if(n>=info_.frame_count) return false;
    decode_one(n); unpack_grayscale(gray); next_frame_=n+1; return true;
}
bool Decoder::next(std::vector<uint8_t>& gray){
    if(next_frame_>=info_.frame_count) return false;
    if(have_decoded_&&decoded_frame_+1==next_frame_){
        decode_record(next_frame_);
    } else {
        decode_one(next_frame_);
    }
    unpack_grayscale(gray); ++next_frame_; return true;
}
}
