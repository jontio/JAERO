#include "jconvolutionalcodec.h"

#include <QDebug>
#include <algorithm>
#include <assert.h>
#include <cstring>
#include <math.h>
#include <iostream>

JConvolutionalCodec::JConvolutionalCodec(QObject *parent) : QObject(parent)
{  
    paddinglength=24*4;

    correct_convolutional_polynomial_t poly[2];
    poly[0]=109;
    poly[1]=79;
    convol = correct_convolutional_create(2, 7, poly);
    constraint=7;
    nparitybits=2;
}

void JConvolutionalCodec::SetCode(int inv_rate, int order,const QVector<quint16>poly,int _paddinglength)
{
    correct_convolutional_destroy(convol);
    convol = correct_convolutional_create(inv_rate, order, poly.data());
    constraint=order;
    nparitybits=inv_rate;
    soft_bits_overlap_buffer_uchar.clear();
    paddinglength=_paddinglength;

}

JConvolutionalCodec::~JConvolutionalCodec()
{
    correct_convolutional_destroy(convol);
}

QVector<int> &JConvolutionalCodec::Decode_hard(const QByteArray& soft_bits_in, int size)//0-->-1 128-->0 255-->1
{

    soft_bits_overlap_buffer_uchar.clear();

    //pack into bytes
    QByteArray hard_bytes_in;
    uchar uchar_cnt=0;
    uchar hard_byte=0;
    int bit_counter=0;
    for(int i=0;i<size||uchar_cnt;i++)
    {
        hard_byte<<=1;
        if(i<soft_bits_in.size())
        {
            if(((uchar)(soft_bits_in.at(i)))>0)hard_byte|=1;
            bit_counter++;
        }
        uchar_cnt++;
        if(uchar_cnt>=8)
        {
            uchar_cnt=0;
            hard_bytes_in.push_back(hard_byte);
            hard_byte=0;
        }
    }

    soft_bits_overlap_buffer_uchar.append(hard_bytes_in);


    //decoce
    decoded.resize(hard_bytes_in.size()/nparitybits);
    size_t dbits=correct_convolutional_decode(convol,(uchar*)soft_bits_overlap_buffer_uchar.data(),bit_counter,(uchar*)decoded.data());
    assert(dbits>0);
    dbits=bit_counter/nparitybits;

    //unpack bytes
    decoded_bits.resize(dbits);
    int bit_ptr=0;
    for(int i=0;i<decoded.size()&&bit_ptr<((int)dbits);i++)
    {
        uchar uch=decoded[i];
        for(int k=0;k<8;k++)
        {
            if(uch&128)decoded_bits[bit_ptr]=1;
             else decoded_bits[bit_ptr]=0;
            uch<<=1;
            bit_ptr++;
        }
    }

    return decoded_bits;

}
QVector<int> &JConvolutionalCodec::Decode_soft(QByteArray& soft_bits_in, int size)//0-->-1 128-->0 255-->1
{
    soft_bits_overlap_buffer_uchar.clear();

    //decode
    const int total_dbits = size / nparitybits;
    decoded.resize(total_dbits);
    size_t dbits=correct_convolutional_decode_soft(convol,reinterpret_cast<const uchar*>(soft_bits_in.constData()),static_cast<size_t>(size),reinterpret_cast<uchar*>(decoded.data()));
    assert(dbits>0);
    (void)dbits;

    //unpack bytes
    decoded_bits.resize(total_dbits);
    const uchar *src = reinterpret_cast<const uchar*>(decoded.constData());
    int *dst = decoded_bits.data();
    int bit_ptr = 0;
    const int full_bytes = total_dbits >> 3;
    for(int i=0;i<full_bytes;i++)
    {
        const uchar uch = src[i];
        dst[bit_ptr + 0] = (uch >> 7) & 1;
        dst[bit_ptr + 1] = (uch >> 6) & 1;
        dst[bit_ptr + 2] = (uch >> 5) & 1;
        dst[bit_ptr + 3] = (uch >> 4) & 1;
        dst[bit_ptr + 4] = (uch >> 3) & 1;
        dst[bit_ptr + 5] = (uch >> 2) & 1;
        dst[bit_ptr + 6] = (uch >> 1) & 1;
        dst[bit_ptr + 7] = uch & 1;
        bit_ptr += 8;
    }
    if(bit_ptr < total_dbits)
    {
        uchar uch = src[full_bytes];
        while(bit_ptr < total_dbits)
        {
            dst[bit_ptr++] = (uch >> 7) & 1;
            uch <<= 1;
        }
    }

    return decoded_bits;

}


QVector<int> &JConvolutionalCodec::Soft_To_Hard_Convert(const QByteArray& soft_bits_in)
{
    decoded_bits.clear();
    for(int i=0;i<soft_bits_in.size();i++)
    {
        if(((uchar)(soft_bits_in.at(i)))>=128)decoded_bits.push_back(1);
         else decoded_bits.push_back(0);
    }
    return decoded_bits;
}

QByteArray& JConvolutionalCodec::Hard_To_Soft_Convert(QByteArray& hard_bits_in)
{

    for(int i=0;i<hard_bits_in.size();i++)
    {
        if(((uchar)(hard_bits_in.at(i)))==0)
        {
            hard_bits_in[i] = uchar(0);
        }
         else
         {
            hard_bits_in[i] = uchar(255);

         }
    }
    return hard_bits_in;
}

QVector<int> &JConvolutionalCodec::Decode_Continuous(QByteArray& soft_bits_in)//0-->-1 128-->0 255-->1
{
    const int k=62;// polys.size()*(paddinglength+constraint_));
    const int overlap_len = soft_bits_overlap_buffer_uchar.size();
    const int in_len = soft_bits_in.size();
    const int total_len = overlap_len + in_len + paddinglength;

    soft_bits_overlap_buffer_uchar.resize(total_len);
    char *overlap_ptr = soft_bits_overlap_buffer_uchar.data();
    if(in_len > 0)
    {
        std::memcpy(overlap_ptr + overlap_len, soft_bits_in.constData(), static_cast<size_t>(in_len));
    }
    if(paddinglength > 0)
    {
        std::memset(overlap_ptr + overlap_len + in_len, 128, static_cast<size_t>(paddinglength));
    }

    //decode
    const int total_dbits = total_len / nparitybits;
    decoded.resize(total_dbits + 1);

    size_t dbits=correct_convolutional_decode_soft(convol,reinterpret_cast<const uchar*>(soft_bits_overlap_buffer_uchar.constData()),static_cast<size_t>(total_len),reinterpret_cast<uchar*>(decoded.data()));
    assert(dbits>0);
    (void)dbits;

    //unpack only the non-padding output slice directly into decoded_bits
    const int start_bit = (paddinglength + 1 > 0) ? (paddinglength + 1) : 0;
    const int req_len = in_len / nparitybits;
    int out_len = 0;
    if(start_bit < total_dbits && req_len > 0)
    {
        out_len = std::min(req_len, total_dbits - start_bit);
    }

    decoded_bits.resize(out_len);
    const uchar *src = reinterpret_cast<const uchar*>(decoded.constData());
    int *dst = decoded_bits.data();
    int bit = start_bit;
    int j = 0;
    while(j < out_len && (bit & 7) != 0)
    {
        dst[j++] = (src[bit >> 3] >> (7 - (bit & 7))) & 1;
        bit++;
    }
    const uchar *byte_ptr = src + (bit >> 3);
    while(j + 8 <= out_len)
    {
        const uchar uch = *byte_ptr++;
        dst[j + 0] = (uch >> 7) & 1;
        dst[j + 1] = (uch >> 6) & 1;
        dst[j + 2] = (uch >> 5) & 1;
        dst[j + 3] = (uch >> 4) & 1;
        dst[j + 4] = (uch >> 3) & 1;
        dst[j + 5] = (uch >> 2) & 1;
        dst[j + 6] = (uch >> 1) & 1;
        dst[j + 7] = uch & 1;
        j += 8;
        bit += 8;
    }
    while(j < out_len)
    {
        dst[j++] = (src[bit >> 3] >> (7 - (bit & 7))) & 1;
        bit++;
    }

    //remove the used data from the padding buffer
    if(in_len >= k)
    {
        soft_bits_overlap_buffer_uchar.resize(k);
        std::memcpy(soft_bits_overlap_buffer_uchar.data(), soft_bits_in.constData() + (in_len - k), static_cast<size_t>(k));
    }
    else
    {
        soft_bits_overlap_buffer_uchar=soft_bits_in.right(k);
        soft_bits_overlap_buffer_uchar.resize(k);
    }

    return decoded_bits;
}

    // unpack the re-encoded bytes
QVector<int> &JConvolutionalCodec::Decode_Continuous_hard(const QByteArray& soft_bits_in)//0-->-1 128-->0 255-->1
{
    int k=(2*nparitybits*paddinglength)/8;//msg is padded frount and back both times by paddinglength
    if(soft_bits_overlap_buffer_uchar.size()!=k)soft_bits_overlap_buffer_uchar.fill(0,k);

    //harden the bits up and pack into bytes
    QByteArray hard_bytes_in;
    uchar uchar_cnt=0;
    uchar hard_byte=0;
    int bit_counter=0;
    for(int i=0;i<soft_bits_in.size()||uchar_cnt;i++)
    {
        hard_byte<<=1;
        if(i<soft_bits_in.size())
        {
            if(((uchar)(soft_bits_in.at(i)))>0)hard_byte|=1;
            bit_counter++;
        }
        uchar_cnt++;
        if(uchar_cnt>=8)
        {
            uchar_cnt=0;
            hard_bytes_in.push_back(hard_byte);
            hard_byte=0;
        }
    }

    soft_bits_overlap_buffer_uchar.append(hard_bytes_in);

    //decode hard
    decoded.resize((soft_bits_overlap_buffer_uchar.size()/nparitybits)+1);
    size_t dbits=correct_convolutional_decode(convol,(uchar*)soft_bits_overlap_buffer_uchar.data(),bit_counter+k*8,(uchar*)decoded.data());
    assert(dbits>0);
    dbits=(bit_counter+k*8)/nparitybits;

    //unpack bytes
    decoded_bits.resize(dbits);
    int bit_ptr=0;
    for(int i=0;i<decoded.size()&&bit_ptr<((int)dbits);i++)
    {
        uchar uch=decoded[i];
        for(int k=0;k<8;k++)
        {
            if(uch&128)decoded_bits[bit_ptr]=1;
             else decoded_bits[bit_ptr]=0;
            uch<<=1;
            bit_ptr++;
        }
    }

    //remove the padding bits from the return data
    decoded_bits=decoded_bits.mid(paddinglength);//(paddinglength/nparitybits);//-(constraint-1)+1);
    decoded_bits=decoded_bits.mid(0,decoded_bits.size()-paddinglength);

    //remove the used data from the padding buffer
    soft_bits_overlap_buffer_uchar=soft_bits_overlap_buffer_uchar.right(k);


    return decoded_bits;
}

void JConvolutionalCodec::printbits(QByteArray msg,int nbits)
{
    int nbitscnt=0;
    QString tstr;for(int u=0;u<msg.size();u++)
    {
        uchar uch=msg[u];
        for(int w=0;w<8;w++)
        {
            uchar bit=0;
            if(uch&128)bit=1;
            tstr+=QString::number(bit);
            uch<<=1;
            nbitscnt++;
            if(nbits>0&&nbitscnt>=nbits)break;
        }
        if(nbits>0&&nbitscnt>=nbits)break;
    }
    qDebug()<<tstr;
}
