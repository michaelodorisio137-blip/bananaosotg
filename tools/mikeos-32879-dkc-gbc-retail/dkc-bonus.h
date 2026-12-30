#ifndef DKC_BONUS_H
#define DKC_BONUS_H
/* Full cartridge bonus entry record, not a guess based on room size.
 * The normal bonus transition stores this 8-byte record pointer at
 * C449; bank4 contains its actual 12-byte level/load record. The
 * route byte 0B denotes the bonus room family. Prove the complete
 * running source map and atlas via dkc_valid before exterior work. */
static unsigned dkb_admitted;
static bool dkb_route(GB_gameboy_t*g){
 if(!dkc_valid||dkc_current<0||g->ram_size<0x3000||g->rom_size<0x125c4)return false;
 unsigned rec=g->ram[0x449]|((unsigned)g->ram[0x44a]<<8);
 if(rec<0x5804||rec>=0x5fc4||(rec-0x5804)%8)return false;
 const uint8_t*r=g->rom+0xc000;unsigned row=r[rec]|((unsigned)r[rec+1]<<8);
 if(row<0x5fc4||row>=0x65c4||(row-0x5fc4)%12||r[row+10]!=0x0b)return false;
 size_t ptr=0xc000+(r[row+5]|((unsigned)r[row+6]<<8))+8;
 const struct dkc_meta*m=&dkc_levels[dkc_current];
 if(m->ptr==ptr)return true;
 /* Alias shared by multiple real bonus entry/object records.
  * Confirm equal dimensions, atlas, and live source map again. */
 for(unsigned i=0;i<DKC_COUNT;i++)if(dkc_levels[i].ptr==ptr){
  const struct dkc_meta*n=&dkc_levels[i];
  return n->w==m->w&&n->h==m->h&&n->art==m->art&&n->bank==m->bank&&
    dkc_maps[i].decoded&&dkc_map_equal(n,dkc_maps[i].raw,g->ram+0x1000);
 }
 return false;
}
static inline unsigned dkb_index(uint8_t t,uint8_t a,unsigned x,unsigned y){
 unsigned v=(a&8?8192:0)+4096+(int8_t)t*16+2*(y^((a&64)?7:0));
 unsigned b=x^((a&32)?0:7);return ((dkc_vram[v]>>b)&1)|(((dkc_vram[v+1]>>b)&1)<<1);
}
static inline int dkb_clamp(int x,int max){return x<0?0:x>=max?max-1:x;}
/* Only the world exterior is changed. In-bounds authored pixels,
 * even beyond the physical LCD, are never touched. The original
 * 160x144 gameplay ROI is always untouched. Actual clipped OAM
 * is reapplied through the existing projection helper. */
static bool dkc_bonus_compose(GB_gameboy_t*g,uint32_t*out,const uint8_t mask[144][320],const bool valid[144],const uint32_t scanpal[144][32],bool rows_pal){
 if(!dkb_route(g))return false;
 const struct dkc_meta*m=&dkc_levels[dkc_current];
 /* Only the two exact fixed-size authored crystal caves are
  * exposed by this special compositor. Larger authored maps
  * already render from the verified room map provider. */
 bool waterfall=m->ptr==0x12668&&g->ram[0x449]==0x94&&g->ram[0x44a]==0x5a&&m->w==160&&m->h==256;
 if(!waterfall&&(m->w!=160||m->h!=144||!(m->ptr==0x12c44||m->ptr==0x12c53)))return false;
 bool used=false;
 for(int y=-48;y<192;y++){
  int wy=dkc_y+y;bool native=y>=0&&y<144;
  int ly=dkb_clamp(y,144);const uint32_t*pal=rows_pal?scanpal[ly]:dkc_palette;
  struct azgb_world_obj_row objrow;
  bool projected=native?azgb_obj_unpack_row(y,&objrow):azgb_obj_matches((uint8_t)dkc_x,(uint8_t)dkc_y,dkc_ctrl)&&azgb_obj_project(y,&objrow);
  for(int x=-80;x<240;x++){
   if(native&&x>=0&&x<160)continue;
   int wx=dkc_x+x,px=x+80;
   if(wx>=0&&wx<m->w&&wy>=0&&wy<m->h)continue;
   if(native&&(!valid[y]||(!azgb_obj_capture_valid[y]&&mask[y][px])))continue;
   /* Choose coherent 80px native material bands, not single-tile
    * columns. Existing cave floor keeps exact vertical placement.
    * Outside the top/bottom preserve the cave rock palette and
    * read real 16x16 dark-rock blocks from below native ground. */
   int sx=wx,sy=wy;
   if(waterfall){
    /* True narrow waterfall room: stone on both banks, flowing water
     * down the middle. Preserve the world x phase of the vertical
     * falls and only continue real bank tile material outside them. */
    if(sy>=256)sy=224+(int)((unsigned)(sy-256)%32);
    if(sy<0)sy=(int)((unsigned)sy&31);
    if(sx<0||sx>=160){
      /* Both original stone banks are sixteen pixels wide. Vary
       * integer source phase for neighboring 16px material clusters,
       * retaining the dark bank immediately beside the authentic fall. */
      int dist=sx<0?-sx: sx-159;
      unsigned hash=dkcbq_hash(dist/16,sy/16,sx<0?17:23);
      if(dist>16)sy=(sy+(int)((hash>>8)&15)-7+256)%256;
      unsigned phase=(unsigned)(sx+(dist>16?(hash&7):0))&15;
      sx=sx<0?(int)phase:144+(int)phase;
    }
   }else{
   if(sx<0||sx>=160){
     /* Three authentic architectural-free rock strips between the
      * letter/barrel columns. Keep material phase in world space. */
     unsigned q=(unsigned)(sx+80)/16;
     static const uint8_t clean[5]={32,64,112,80,32};
     sx=clean[(q+((unsigned)sy/48))%5]+((unsigned)sx&15);
     /* Retail letter and barrel puzzle art is baked into the
      * central map, so never reuse those middle rows outside. */
     if(sy>=48&&sy<64)sy=24+((unsigned)sy&15);
     else if(sy>=64&&sy<80)sy=88+((unsigned)sy&15);
   }
   if(sy<0){
     int phase=((unsigned)(sy+48)/16)&1;
     sx=16+((unsigned)(sx+phase*48)%128);
     sy=80+((unsigned)(sy+48)%32);
   }else if(sy>=144){
     sx=48+((unsigned)(sx+((sy-144)/16)*16)%80);
     sy=136+((unsigned)(sy-144)%8);
   }
   }
   uint8_t t,a;if(!dkc_tile(m,dkc_maps[dkc_current].raw,g->rom,g->rom_size,sx,sy,&t,&a))continue;
   unsigned raw=dkb_index(t,a,(unsigned)sx&7,(unsigned)sy&7);
   out[(y+48)*320+px]=pal[4*(a&7)+raw];
   if(projected)azgb_obj_repair_pixel(&objrow,px,raw,!!(a&0x80),dkc_ctrl,&out[(y+48)*320+px]);
   used=true;
  }
 }
 if(used)dkb_admitted++;return used;
}
#endif
