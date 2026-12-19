#include "bad1.hpp"
#include <iostream>
#include <vector>
#include <cstdlib>
int main(int argc,char**argv){
 try{
  if(argc!=8){std::cerr<<"usage: bad1_encode WIDTH HEIGHT FPS_NUM FPS_DEN FRAME_COUNT INPUT.raw OUTPUT.bad1\n";return 2;}
  bad1::Info i; i.width=std::stoul(argv[1]); i.height=std::stoul(argv[2]); i.fps_num=std::stoul(argv[3]); i.fps_den=std::stoul(argv[4]); i.frame_count=std::stoul(argv[5]);
  size_t bytes=size_t(i.width)*i.height; std::ifstream in(argv[6],std::ios::binary); if(!in) throw std::runtime_error("cannot open raw input");
  bad1::Encoder enc(argv[7],i); std::vector<uint8_t> frame(bytes);
  for(uint32_t n=0;n<i.frame_count;n++){in.read(reinterpret_cast<char*>(frame.data()),std::streamsize(bytes));if(size_t(in.gcount())!=bytes)throw std::runtime_error("raw input ended before requested frame count");enc.add_frame(frame.data());}
  char extra; if(in.get(extra)) std::cerr<<"warning: raw input contains trailing data; ignored\n";
  enc.finish();
  const uint64_t key_bytes=enc.keyframe_payload_bytes();
  const uint64_t delta_bytes=enc.delta_payload_bytes();
  const uint64_t payload_bytes=key_bytes+delta_bytes;
  std::cout<<"Encoded "<<i.frame_count<<" frames.\n"
           <<"  keyframe payloads: "<<key_bytes<<" bytes\n"
           <<"  delta payloads:    "<<delta_bytes<<" bytes\n"
           <<"  total payloads:    "<<payload_bytes<<" bytes ("
           <<(payload_bytes/1048576.0)<<" MiB)\n";
  return 0;
 }catch(const std::exception&e){std::cerr<<"bad1_encode: "<<e.what()<<"\n";return 1;}
}
