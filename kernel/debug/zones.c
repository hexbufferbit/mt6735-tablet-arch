// find every ramoops zone (page starting with "DBGC") and leave its own address in it
void zones(void){ for(unsigned p=0x43f10000;p<0x43ff0000;p+=0x1000){ volatile unsigned*z=(void*)p; if(z[0]!=0x43474244)continue;
  volatile char*t=(void*)(p+12); const char*m; int i=0; char h[]={'Q','7','8',' ','z','o','n','e',' '}; for(;i<9;i++)t[i]=h[i]; unsigned os=z[2];
  for(int k=28;k>=0;k-=4)t[i++]="0123456789abcdef"[(p>>k)&15]; t[i++]=' '; for(int k=28;k>=0;k-=4)t[i++]="0123456789abcdef"[(os>>k)&15]; t[i++]='\n'; z[1]=z[2]=i; } }
