/* Copyright (c) 2006-2007 Christopher J. W. Lloyd <cjwl@objc.net>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#include <stdio.h>
#include <string.h>
#include <math.h>

#import <Foundation/NSLocale.h>
#import <Foundation/NSStringFormatter.h>
#import <Foundation/NSAutoreleasePool-private.h>
#import <Foundation/NSRaiseException.h>

#import "NSString_unicodePtr.h"
#import "NSString_cString.h" //appendCString
#import "unibuffer.h"

typedef struct {
   NSZone *zone;
   unsigned max,length;
   unichar *characters;
} NSStringBuffer;

static inline void prepForUse(NSStringBuffer *buffer,NSZone *zone){
   buffer->zone=zone;
   buffer->max=1024;
   buffer->length=0;
   buffer->characters=NSZoneMalloc(buffer->zone,sizeof(unichar)*buffer->max);
}

static inline void makeRoomForNcharacters(NSStringBuffer *buffer,NSUInteger n){
   if(buffer->length+n>buffer->max){
    while(buffer->length+n>buffer->max)
     buffer->max*=2;

    buffer->characters=NSZoneRealloc(buffer->zone,buffer->characters,sizeof(unichar)*buffer->max);
   }
}

static inline void appendCharacter(NSStringBuffer *buffer,unichar unicode){
   makeRoomForNcharacters(buffer,1);

   buffer->characters[buffer->length++]=unicode;
}

static inline void appendCharacters(NSStringBuffer *buffer,unichar *characters,NSUInteger length,unichar fillChar,BOOL leftAdj,int fieldWidth){
   NSUInteger i;

   makeRoomForNcharacters(buffer,(fieldWidth>length)?fieldWidth:length);

   if(!leftAdj && fieldWidth>length){
    for(i=0;i<fieldWidth-length;i++)
     buffer->characters[buffer->length++]=fillChar;
   }

   for(i=0;i<length;i++)
    buffer->characters[buffer->length++]=characters[i];

   if(leftAdj && fieldWidth>length){
    for(i=0;i<fieldWidth-length;i++)
     buffer->characters[buffer->length++]=' ';
   }
}

static inline void appendUnichar(NSStringBuffer *buffer,unichar code,unichar fillChar,BOOL leftAdj,int fieldWidth){
   appendCharacters(buffer,&code,1,fillChar,leftAdj,fieldWidth);
}

static inline void appendUnicodeString(NSStringBuffer *buffer,unichar *characters,unichar fillChar,BOOL leftAdj,int fieldWidth){
   NSInteger length;
   
   for(length=0;characters[length]!=0x0000;length++)
    ;
   appendCharacters(buffer,characters,length,fillChar,leftAdj,fieldWidth);
}

static inline void reverseCharacters(unichar *characters,unsigned length){
   unsigned i;
   unichar  tmp;

    // reverse chars
   for(i=0;i<length/2;i++){
    tmp=characters[i];
    characters[i]=characters[(length-1)-i];
    characters[(length-1)-i]=tmp;
   }
}

static inline void appendReversed(NSStringBuffer *buffer,
 unichar *characters,unsigned length,
 unichar fillChar,BOOL leftAdj,int fieldWidth){
   reverseCharacters(characters,length);
   appendCharacters(buffer,characters,length,fillChar,leftAdj,fieldWidth);
}

static inline void appendDecimal(NSStringBuffer *buffer,long long value,unichar fillChar,BOOL leftAdj,BOOL plusSign,BOOL spaceSign,int fieldWidth,NSString *groupingSeparator,NSUInteger groupingSize){
    unsigned length=0,numberOfIntegralDigits=0;
    unichar  characters[100];
    unichar  sign=(value<0)?'-':plusSign?'+':spaceSign?' ':'\0';
    NSUInteger groupingLength=[groupingSeparator length];
    unichar    groupingBuffer[groupingLength];

    [groupingSeparator getCharacters:groupingBuffer];
    
    unsigned long long uvalue=(value<0)?(unsigned long long)(-(value+1))+1:(unsigned long long)value;
 
    while(uvalue){
     numberOfIntegralDigits++;
     characters[length++]=(uvalue%10)+'0';
     uvalue/=10;
     
     if(groupingSize){
      if((numberOfIntegralDigits%groupingSize)==0){
       NSInteger count=groupingLength; // we append backwards because the string gets reversed
       
       while(--count>=0)
        characters[length++]=groupingBuffer[count];
    }
     }
    }

    if(length==0)
     characters[length++]='0';
    else if(sign)
     characters[length++]=sign;

    appendReversed(buffer,characters,length,fillChar,leftAdj,fieldWidth);
}

static inline void appendOctal(NSStringBuffer *buffer,unsigned long long value,
  unichar fillChar,BOOL leftAdj,int fieldWidth){
    unsigned length=0;
    unichar  characters[100];

    while(value){
     characters[length++]=(value&0x07)+'0';
     value>>=3;
    }

    if(length==0)
     characters[length++]='0';

    appendReversed(buffer,characters,length,fillChar,leftAdj,fieldWidth);
}

static inline void appendHex(NSStringBuffer *buffer,unsigned long long value,
  unichar fillChar,BOOL leftAdj,int fieldWidth,const char *hexes){
    unsigned length=0;
    unichar  characters[100];

    while(value){
     characters[length++]=hexes[value&0x0F];
     value>>=4;
    }

    if(length==0)
     characters[length++]='0';

    appendReversed(buffer,characters,length,fillChar,leftAdj,fieldWidth);
}

static inline void appendUnsigned(NSStringBuffer *buffer,unsigned long long value,
  unichar fillChar,BOOL leftAdj,int fieldWidth,NSString *groupingSeparator,NSUInteger groupingSize){
    unsigned length=0,numberOfIntegralDigits=0;
    unichar  characters[100];
    NSUInteger groupingLength=[groupingSeparator length];
    unichar    groupingBuffer[groupingLength];

    [groupingSeparator getCharacters:groupingBuffer];

    while(value){
     numberOfIntegralDigits++;
     characters[length++]=(value%10)+'0';
     value/=10;

     if(groupingSize){
      if((numberOfIntegralDigits%groupingSize)==0){
       NSInteger count=groupingLength; // we append backwards because the string gets reversed
       
       while(--count>=0)
        characters[length++]=groupingBuffer[count];
    }
     }
    }

    if(length==0)
     characters[length++]='0';

    appendReversed(buffer,characters,length,fillChar,leftAdj,fieldWidth);
}

static inline void appendCString(NSStringBuffer *buffer,const char *cString,
  unichar fillChar,BOOL leftAdj,int fieldWidth){
   NSUInteger length;
   unichar *characters;

   if(cString==NULL)
    cString="(null pointer)";

   characters=NSString_anyCStringToUnicode(NSASCIIStringEncoding,cString,strlen(cString),&length,NULL);
   appendCharacters(buffer,characters,length,fillChar,leftAdj,fieldWidth);

   NSZoneFree(NULL,characters);
}

static inline void appendCStringChar(NSStringBuffer *buffer,char c,
  unichar fillChar,BOOL leftAdj,int fieldWidth){
   char cString[2]={c,'\0'};
   appendCString(buffer,cString,fillChar,leftAdj,fieldWidth);
}

double roundDouble(double value) {
   char *p = (char *)&value;

#ifdef WINDOWS
   value = round(value);
#else
// some OS's don't have round(), Linux?
   value = (value < 0.0) ? ceil(value-0.5) : floor(value+0.5);
#endif

#ifdef __LITTLE_ENDIAN__
   p[0] |= 0x01;
#else
   p[7] |= 0x01;
#endif   

   return value;
}

static inline void appendFloat(NSStringBuffer *buffer,double value,
  unichar fillChar,BOOL leftAdj,BOOL plusSign,BOOL spaceSign,
  int fieldWidth,int precision,BOOL gFormat,BOOL altForm,NSDictionary *locale,NSString *groupingSeparator,NSUInteger groupingSize){
   int valueType=fpclassify(value);
  
   if(valueType==FP_INFINITE)
    appendCString(buffer,(value>0.0)?"inf":"-inf",' ',leftAdj,fieldWidth);
   else if(valueType==FP_NAN)
    appendCString(buffer,"nan",' ',leftAdj,fieldWidth);
   else{
    double   integral,fractional,power;
    unsigned i,j,length=0,numberOfIntegralDigits=0;
    unichar  characters[100];
    // copysign will give the correct result for negatve zero
    unichar  sign=(copysign(1.0,value)<0)?'-':plusSign?'+':spaceSign?' ':'\0';
    NSUInteger groupingLength=[groupingSeparator length];
    unichar    groupingBuffer[groupingLength];

    [groupingSeparator getCharacters:groupingBuffer];

   if (value != 0.0)
    {
       value=fabs(value);
       if (!gFormat)
         power=pow(10.0,precision);
       else 
         power=pow(10.0,precision-1-floor(log10(value)));

		// Using modf to get the integral part is giving us some precision problems for the fractional part 
		// leading to 1.2 being printed as 1.1999999..
		// So let's do it our own way
		integral = trunc(value);
		fractional = roundDouble(power * (value - integral)) / power;;
		// Add some epsilon smaller than the precision to fix rounding problems
		fractional+= pow(10., -precision-6); // Apple: rounding must not bump the last digit (host probe: X5-fprobe S1_fmt_float)
		if (fractional >= 1.) {
			// Rounding to next integral
			integral++;
			fractional = 0;
		}
	} else {
		integral = fractional = 0.;
	}
	   
	   BOOL intZero=integral<1.0; 

    while(integral>=1.0){
     numberOfIntegralDigits++;
     characters[length++]=(unichar)fmod(integral,10.0)+'0';
     integral/=10.0;

     if(groupingSize){
      if((numberOfIntegralDigits%groupingSize)==0){
       NSInteger count=groupingLength; // we append backwards because the string gets reversed
       
       while(--count>=0)
        characters[length++]=groupingBuffer[count];
    }
     }
    }

    if(gFormat)
      precision -= numberOfIntegralDigits;

    if(length==0)
     characters[length++]='0';
    if(sign)
     characters[length++]=sign;

    reverseCharacters(characters,length);

    if(precision>0){
     NSString *seperatorString;
     unichar   decimalSeperator;
     
     if([locale isKindOfClass:[NSLocale class]])
      seperatorString = [locale objectForKey:NSLocaleDecimalSeparator];
     else
      seperatorString = [[NSLocale systemLocale] objectForKey:NSLocaleDecimalSeparator];
     if(seperatorString==nil && [locale isKindOfClass:[NSLocale class]])
      seperatorString = [locale objectForKey:@"NSDecimalSeparator"];
      
     decimalSeperator=([seperatorString length]>0)?[seperatorString characterAtIndex:0]:'.';
     
     unsigned start=length;
     BOOL     fractZero=YES;
     characters[length++]=decimalSeperator;
     for(i=0,j=0;i<precision;i++,j++,length++){
      fractional*=10.0;
	  if((characters[length]=(unichar)fmod(fractional,10.0)+'0')!='0')
       fractZero=NO;
      else if (gFormat && intZero && fractZero && (j - i) < 5)
         i--;
     }

     if (gFormat)
     {
         if (intZero && fractZero)
            if(altForm)
               length=start + precision;
            else
               length=start;
       
         else if(!altForm)
         {
            while (characters[length-1] == '0')
               length--;
            if (characters[length-1] == decimalSeperator)
               length--;
         }
      }
    }

    appendCharacters(buffer,characters,length,fillChar,leftAdj,fieldWidth);
   }
}

static inline void appendObject(NSStringBuffer *buffer,id object,
  unichar fillChar,BOOL leftAdj,int fieldWidth){
   /* %@ ignores field width, left-justification, fill and precision on the
      host (F145-iso fmt-nil: %10@ -> x, %-10@ -> x, nil -> (null)). */
   if(object==nil)
    appendCString(buffer,"(null)",0,NO,0);
   else {
    NSString *string=[object description];
    unibuffer ubuffer=NewUnibufferWithString(string);

    appendCharacters(buffer,ubuffer.characters,ubuffer.length,0,NO,0);

    FreeUnibuffer(ubuffer);
   }
}

static inline unichar *prepForReturn(NSStringBuffer *buffer,NSUInteger *lengthp){

   *lengthp=buffer->max=buffer->length;
   buffer->characters=NSZoneRealloc(buffer->zone,buffer->characters,sizeof(unichar)*buffer->max);

   return buffer->characters;
}

unichar *NSCharactersNewWithFormat(NSString *format,NSDictionary *locale,va_list arguments,NSUInteger *lengthp,NSZone *zone){
   return NSCharactersNewWithFormatAndGrouping(format,locale,arguments,lengthp,zone,nil,0);
}

/* Apple's -[NSString stringWithFormat:] supports POSIX positional arguments
 * such as %2$d.  va_list cannot be indexed, so pre-scan the format to learn the
 * promoted type of every argument slot, copy the arguments into a local array,
 * and read them by index during conversion.  Apple: CFString formatting;
 * host probe Z3-fprobe pos_int / pos_obj / pos_mix. */
typedef enum {
    ARG_VOID=0, ARG_INT, ARG_UINT, ARG_LONG, ARG_ULONG,
    ARG_LLONG, ARG_ULLONG, ARG_DOUBLE, ARG_PTR
} ArgKind;

typedef union {
    long long i;
    unsigned long long u;
    double d;
    void *p;
} ArgValue;

typedef struct { ArgKind kind[64]; int maxIndex; } ArgMap;

static ArgKind argKindForConversion(unichar c,unichar mod){
    switch(c){
     case 'd': case 'D': case 'i': case 'c': case 'C':
      if(mod=='l') return ARG_LONG;
      if(mod=='q') return ARG_LLONG;
      if(mod=='z') return ARG_LONG;
      return ARG_INT;
     case 'o': case 'u': case 'U': case 'x': case 'X':
      if(mod=='l') return ARG_ULONG;
      if(mod=='q') return ARG_ULLONG;
      if(mod=='t') return ARG_ULONG;
      return ARG_UINT;
     case 'f': case 'e': case 'E': case 'g': case 'G': return ARG_DOUBLE;
     case 'n': case 's': case 'S': case 'p': case '@': return ARG_PTR;
     default: return ARG_VOID;
    }
}

static void scanFormatArgs(unichar *fmt,NSUInteger len,ArgMap *map){
    NSUInteger i=0;
    int seq=0,k;
    unichar mod=0;
    map->maxIndex=0;
    for(k=0;k<64;k++) map->kind[k]=ARG_VOID;
    while(i<len){
     if(fmt[i]!='%'){ i++; continue; }
     i++;
     if(i<len && fmt[i]=='%'){ i++; continue; }
     mod=0;
     int idx=0;
     while(i<len){
      unichar c=fmt[i];
      if(c>='0' && c<='9'){
       NSUInteger j=i;
       while(j<len && fmt[j]>='0' && fmt[j]<='9') j++;
       if(j<len && fmt[j]=='$'){
        idx=0;
        while(i<j) idx=idx*10+(fmt[i++]-'0');
        i=j+1;
       } else i=j;
       continue;
      }
      if(c=='*'){
       int a=(idx>0)?idx:(++seq);
       if(a>0 && a<64) map->kind[a]=ARG_INT;
       if(a>map->maxIndex) map->maxIndex=a;
       idx=0; i++; continue;
      }
      if(c=='.' || c=='#' || c=='-' || c=='+' || c==' ' || c=='0'){ i++; continue; }
      if(c=='h' || c=='l' || c=='q' || c=='z' || c=='t'){ mod=c; i++; continue; }
      ArgKind kind=argKindForConversion(c,mod);
      if(kind!=ARG_VOID){
       int a=(idx>0)?idx:(++seq);
       if(a>0 && a<64) map->kind[a]=kind;
       if(a>map->maxIndex) map->maxIndex=a;
      }
      i++;
      break;
     }
    }
}

#define VINT(t)  (argMap.maxIndex ? (t)argSlots[eff].i : va_arg(arguments,t))
#define VUINT(t) (argMap.maxIndex ? (t)argSlots[eff].u : va_arg(arguments,t))
#define VDBL     (argMap.maxIndex ? argSlots[eff].d : va_arg(arguments,double))
#define VPTR(t)  (argMap.maxIndex ? (t)argSlots[eff].p : va_arg(arguments,t))

unichar *NSCharactersNewWithFormatAndGrouping(NSString *format,NSDictionary *locale,va_list arguments,NSUInteger *lengthp,NSZone *zone,NSString *groupingSeparator,NSInteger groupingSize){
   NSUInteger  pos,fmtLength=[format length];
   unichar   fmtBuffer[fmtLength],unicode;
   NSStringBuffer result;
   ArgMap    argMap;
   ArgValue  argSlots[64];
   int       seqIndex=0,eff=0,argIndex=0;

   unichar fillChar=' ',dwModify=' ';
   BOOL    altForm=NO,leftAdj=NO,plusSign=NO,spaceSign=NO;
   int     fieldWidth=0,precision=6;

   enum {
    STATE_SCANNING,
    STATE_PERCENT,
    STATE_FIELDWIDTH,
    STATE_PRECISION,
    STATE_MODIFIER,
    STATE_CONVERSION
   } state=STATE_SCANNING;

   [format getCharacters:fmtBuffer];
   scanFormatArgs(fmtBuffer,fmtLength,&argMap);
   if(argMap.maxIndex>0){
    int a;
    for(a=1;a<=argMap.maxIndex;a++){
     switch(argMap.kind[a]){
      case ARG_INT:    argSlots[a].i=va_arg(arguments,int); break;
      case ARG_UINT:   argSlots[a].u=va_arg(arguments,unsigned int); break;
      case ARG_LONG:   argSlots[a].i=va_arg(arguments,long); break;
      case ARG_ULONG:  argSlots[a].u=va_arg(arguments,unsigned long); break;
      case ARG_LLONG:  argSlots[a].i=va_arg(arguments,long long); break;
      case ARG_ULLONG: argSlots[a].u=va_arg(arguments,unsigned long long); break;
      case ARG_DOUBLE: argSlots[a].d=va_arg(arguments,double); break;
      case ARG_PTR:    argSlots[a].p=va_arg(arguments,void *); break;
      default: break;
     }
    }
   }

   prepForUse(&result,zone);

   for(pos=0;pos<fmtLength;pos++){
    unicode=fmtBuffer[pos];

    switch(state){

     case STATE_SCANNING:
      if(unicode!='%')
       appendCharacter(&result,unicode);
      else{
       argIndex=0;
       fillChar=dwModify=' ';
       altForm=leftAdj=plusSign=spaceSign=NO;
       fieldWidth=0;
       precision=6;
       state=STATE_PERCENT;
      }
      break;

     case STATE_PERCENT:
      switch(unicode){

       case '#': altForm=YES; break;
       case '0': fillChar='0'; break;
       case '-': leftAdj=YES; break;
       case '+': plusSign=YES; break;
       case ' ': spaceSign=YES; break;

       default:
        pos--;
        state=STATE_FIELDWIDTH;
        break;
      }
      break;

     case STATE_FIELDWIDTH:
      if(unicode>='0' && unicode<='9'){
       NSUInteger j=pos;
       while(j<fmtLength && fmtBuffer[j]>='0' && fmtBuffer[j]<='9') j++;
       if(j<fmtLength && fmtBuffer[j]=='$'){
        argIndex=0;
        while(pos<j) argIndex=argIndex*10+(fmtBuffer[pos++]-'0');
        state=STATE_MODIFIER;
       } else fieldWidth=fieldWidth*10+(unicode-'0');
      } else switch(unicode){

       case '*': {
        int e=(argMap.maxIndex>0)?++seqIndex:0;
        fieldWidth=argMap.maxIndex?(int)argSlots[e].i:va_arg(arguments,int);
        if(fieldWidth<0){
         leftAdj=YES;
         fieldWidth=-fieldWidth;
        }
       }
        break;

       case '$': // stray positional marker: ignore
        state=STATE_MODIFIER;
        break;
        
       case '.':
        precision=0;
        state=STATE_PRECISION;
        break;

       default:
        pos--;
        state=STATE_MODIFIER;
        break;
      }
      break;

     case STATE_PRECISION:
      switch(unicode){

       case '0': case '1': case '2': case '3': case '4':
       case '5': case '6': case '7': case '8': case '9':
        precision=precision*10+(unicode-'0');
        break;

       case '*': { // fix
        int e=(argMap.maxIndex>0)?++seqIndex:0;
        precision=argMap.maxIndex?(int)argSlots[e].i:va_arg(arguments,int);
       }
        break;

       default:
        pos--;
        state=STATE_MODIFIER;
        break;
      }
      break;

     case STATE_MODIFIER:
      switch(unicode){

       case 'h': case 'l': case 'q':
        // New Cocoa special modes for NSInteger and NSUInteger
        case 'z': case 't':
        dwModify=unicode;
        break;

       default:
        pos--;
        state=STATE_CONVERSION;
        break;
      }
      break;

     case STATE_CONVERSION:
      eff=0;
      if(argMap.maxIndex>0 && unicode!='%')
       eff=(argIndex>0)?argIndex:++seqIndex;
      switch(unicode){

       case 'd': case 'D': case 'i':{
         long long value;

         if(dwModify=='h')
          value=(short)VINT(int);
         else if(dwModify=='l')
          value=VINT(long);
         else if(dwModify=='q')
          value=VINT(long long);
         else if(dwModify=='z')
          value=VINT(NSInteger);
         else
          value=VINT(int);

         appendDecimal(&result,value,fillChar,leftAdj,plusSign,spaceSign,fieldWidth,groupingSeparator,groupingSize);
        }
        break;

       case 'o': {
         unsigned long long value;

         if(dwModify=='h')
          value=(unsigned short)VINT(int);
         else if(dwModify=='l')
          value=VUINT(unsigned long);
         else if(dwModify=='q')
          value=VUINT(unsigned long long);
         else
          value=VUINT(unsigned int);

         appendOctal(&result,value,fillChar,leftAdj,fieldWidth);
        }
        break;

       case 'x':{
         unsigned long long value;

         if(dwModify=='h')
          value=(unsigned short)VINT(int);
         else if(dwModify=='l')
          value=VUINT(unsigned long);
         else if(dwModify=='q')
          value=VUINT(unsigned long long);
         else if(dwModify=='t')
          value=VINT(NSUInteger);
         else
          value=VUINT(unsigned int);

         appendHex(&result,value,fillChar,leftAdj,fieldWidth,"0123456789abcdef");
        }
        break;

       case 'X':{
         unsigned long long value;

         if(dwModify=='h')
          value=(unsigned short)VINT(int);
         else if(dwModify=='l')
          value=VUINT(unsigned long);
         else if(dwModify=='q')
          value=VUINT(unsigned long long);
         else if(dwModify=='t')
          value=VINT(NSUInteger);
         else
          value=VUINT(unsigned int);

         appendHex(&result,value,fillChar,leftAdj,fieldWidth,"0123456789ABCDEF");
        }
        break;

       case 'u': case 'U': {
         unsigned long long value;

         if(dwModify=='h')
          value=(unsigned short)VINT(int);
         else if(dwModify=='l')
          value=VUINT(unsigned long);
         else if(dwModify=='q')
          value=VUINT(unsigned long long);
         else if(dwModify=='t')
          value=VINT(NSUInteger);
         else
          value=VUINT(unsigned int);

         appendUnsigned(&result,value,fillChar,leftAdj,fieldWidth,groupingSeparator,groupingSize);
        }
        break;

       case 'c':
        appendCStringChar(&result,VINT(int),fillChar,leftAdj,fieldWidth);
        break;

       case 'C':
        appendUnichar(&result,VINT(int),fillChar,leftAdj,fieldWidth);
        break;

       case 's':
        appendCString(&result,VPTR(char *),fillChar,leftAdj,fieldWidth);
        break;

       case 'S':
        appendUnicodeString(&result,VPTR(unichar *),fillChar,leftAdj,fieldWidth);
        break;

       case 'f':{
         double value;

         if(dwModify=='l')
          value=VDBL;
         else
          value=VDBL;

         appendFloat(&result,value,fillChar,leftAdj,plusSign,spaceSign,fieldWidth,precision,NO,NO,locale,groupingSeparator,groupingSize);
        }
        break;

        case 'e': case 'E':{
          double value = VDBL;
          char fmt[16], buf[512];

          // Apple: %e/%E is scientific notation.  The old code called the
          // fixed-point appendFloat() used by %f, so 123456.0 printed as
          // "123456.000000" instead of "1.234560e+05".
          // host probe: X5-fprobe S1_fmt_float.
          snprintf(fmt,sizeof(fmt),"%%.%d%c",precision,unicode);
          snprintf(buf,sizeof(buf),fmt,value);
          appendCString(&result,buf,fillChar,leftAdj,fieldWidth);
         }
         break;

       case 'g': case 'G':{
         double value = VDBL;
         char fmt[16], buf[512];
         int  flen=0;

         // Apple: %g/%G is C printf's general format.  The old hand-rolled
         // appendFloat() never switched to exponent notation, so %.3g of
         // 1234.5678 printed "1234" instead of "1.23e+03".  Use the same
         // libc formatter as the %e case (host probe: X5-fprobe
         // S1_fmt_mix / S1_fmt_float).
         fmt[flen++]='%';
         if (plusSign) fmt[flen++]='+';
         else if (spaceSign) fmt[flen++]=' ';
         if (altForm) fmt[flen++]='#';
         flen+=snprintf(fmt+flen,sizeof(fmt)-flen,".%d%c",precision,unicode);
         snprintf(buf,sizeof(buf),fmt,value);
         if ([locale isKindOfClass:[NSLocale class]]) {
             /* snprintf always emits '.', but the locale may name another
                decimal separator (host: NSNumber descriptionWithLocale). */
             NSString *sep = [locale objectForKey:NSLocaleDecimalSeparator];
             if (sep == nil)
                 sep = [locale objectForKey:@"NSDecimalSeparator"];
             if ([sep length] > 0) {
                 char *dot = strchr(buf, '.');
                 if (dot != NULL)
                     *dot = (char)[sep characterAtIndex:0];
             }
         }
         appendCString(&result,buf,fillChar,leftAdj,fieldWidth);
        }
        break;

       case 'p':{
        char pointer[32];
        snprintf(pointer,sizeof(pointer),"0x%llx",(unsigned long long)VPTR(void *));
        appendCString(&result,pointer,fillChar,leftAdj,fieldWidth);
        break;
       }

       case 'n':
        *VPTR(int *)=result.length;
        break;

       case '@':
        appendObject(&result,VPTR(id),fillChar,leftAdj,fieldWidth);
        break;

       case '%':
        appendCharacter(&result,'%');
        break;
      }
      state=STATE_SCANNING;
      break;
    }

   }

   return prepForReturn(&result,lengthp);
}

NSString *NSStringNewWithFormat(NSString *format,NSDictionary *locale,
  va_list arguments,NSZone *zone) {
   NSUInteger  length;
   unichar  *unicode;

   unicode=NSCharactersNewWithFormat(format,locale,arguments,&length,NULL);

   return NSString_unicodePtrNewNoCopy(zone,unicode,length,YES);
}

NSString *NSStringWithFormat(NSString *format,...) {
   va_list arguments;

   va_start(arguments,format);

   NSString *result=NSAutorelease(NSStringNewWithFormat(format,nil,arguments,NULL));
   va_end(arguments);
   return result;
}

NSString *NSStringWithFormatArguments(NSString *format,va_list arguments) {
   return NSAutorelease(NSStringNewWithFormat(format,nil,arguments,NULL));
}

NSString *NSStringWithFormatAndLocale(NSString *format,NSDictionary *locale,...) {
   va_list arguments;

   va_start(arguments,locale);

   NSString *result=NSAutorelease(NSStringNewWithFormat(format,locale,arguments,NULL));
   
   va_end(arguments);
   
   return result;
}

