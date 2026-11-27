"""Exact 150% native crops. Nearest-neighbour enlargement adds no invented edge detail."""
import argparse
from PIL import Image,ImageDraw,ImageFont
from rt_stage_e2 import ART
from rt_stage_e2_metrics import frame_list

def sheet(night,day,name):
    columns=("Point sample, reconstruction 0","Stage E, 7 x 7 colour filter","Stage E2, four coverage samples")
    scenes=(("Shore 1502 A",1502,("old-night-0","old-night-1",night),(575,565,935,797)),
            ("Near grass 3480 A",3480,("old-day-0","old-day-1",day),(70,492,430,724)))
    font=ImageFont.truetype("C:/Windows/Fonts/segoeui.ttf",21)
    out=Image.new("RGB",(1652,850),(19,21,24));draw=ImageDraw.Draw(out)
    for i,label in enumerate(columns):draw.text((12+i*548,10),label,font=font,fill="white")
    for row,(label,frame,arms,rect) in enumerate(scenes):
        y=52+row*397;draw.text((12,y),label,font=font,fill=(220,226,235))
        for col,arm in enumerate(arms):
            picture=Image.open(frame_list(arm,frame,1)[0]).convert("RGB")
            out.paste(picture.crop(rect).resize((540,348),Image.Resampling.NEAREST),(12+548*col,y+34))
    out.save(ART/name,quality=94,subsampling=0,optimize=True)

if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("night");p.add_argument("day")
    p.add_argument("--name",default="owner-preview.jpg",choices=("owner-preview.jpg","serial-preview.jpg"))
    args=p.parse_args();sheet(args.night,args.day,args.name)
