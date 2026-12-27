using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using Concentus.Enums;
using Concentus.Structs;
using TSLib;
using TSLib.Full;

sealed class Audio {
    readonly short[] samples=new short[1920];
    readonly byte[] packet=new byte[400];
    readonly OpusEncoder mono=new(48000,1,OpusApplication.OPUS_APPLICATION_AUDIO){Bitrate=40000};
    readonly OpusEncoder stereo=new(48000,2,OpusApplication.OPUS_APPLICATION_AUDIO){Bitrate=80000};
    public ReadOnlySpan<byte> Encode(byte[] pcm,bool music){
        if(pcm.Length!=3840) throw new InvalidDataException();
        Buffer.BlockCopy(pcm,0,samples,0,3840);
        if(!music) for(int i=0;i<960;i++) samples[i]=(short)((samples[2*i]+samples[2*i+1])/2);
        int n=(music?stereo:mono).Encode(samples,0,960,packet,0,packet.Length);
        return packet.AsSpan(0,n);
    }
}

static class Program {
    static IdentityData Identity(string file){
        if(!OperatingSystem.IsWindows()) throw new PlatformNotSupportedException();
        if(File.Exists(file)){
            var raw=ProtectedData.Unprotect(File.ReadAllBytes(file),null,DataProtectionScope.CurrentUser);
            var fields=Encoding.UTF8.GetString(raw).Split(':');
            ulong offset=ulong.Parse(fields[0]);
            return TsCrypt.LoadIdentityDynamic(fields[1],offset,offset).Unwrap();
        }
        var identity=TsCrypt.GenerateNewIdentity(8);
        var bytes=Encoding.UTF8.GetBytes(identity.ValidKeyOffset+":"+identity.PublicAndPrivateKeyString);
        using var stream=new FileStream(file,FileMode.CreateNew,FileAccess.Write);
        stream.Write(ProtectedData.Protect(bytes,null,DataProtectionScope.CurrentUser));
        return identity;
    }
    static void Report(string message){Console.WriteLine(message);Console.Out.Flush();}
    static int Main(string[] args){
        Console.InputEncoding=new UTF8Encoding(false);
        Console.OutputEncoding=new UTF8Encoding(false);
        try{
            var audio=new Audio();
            using var client=new TsFullClient();
            if(args.Length==1 && args[0]=="--test"){
                var pcm=new byte[3840];
                for(int i=0;i<pcm.Length;i++) pcm[i]=(byte)(i%127);
                foreach(bool stereo in new[]{false,true}){
                    var bytes=audio.Encode(pcm,stereo).ToArray();
                    int channels=stereo?2:1;
                    var output=new short[960*channels];
                    if(new OpusDecoder(48000,channels).Decode(bytes,0,bytes.Length,output,0,960,false)!=960 ||
                       output.All(x=>x==0)) return 2;
                }
                string file=Path.Combine(Environment.CurrentDirectory,Guid.NewGuid()+".test");
                try{
                    var local=Identity(file);
                    if(local.ClientUid.Value!=Identity(file).ClientUid.Value) return 3;
                    using var listener=new System.Net.Sockets.UdpClient(new System.Net.IPEndPoint(System.Net.IPAddress.Loopback,0));
                    listener.Client.ReceiveTimeout=3500;
                    client.Connect(new ConnectionDataFull{
                        Identity=local,Address=listener.Client.LocalEndPoint!.ToString(),
                        Username="Test(bot)",VersionSign=VersionSign.VER_WIN_3_X_X,
                        DefaultChannel="",DefaultChannelPassword=Password.FromPlain(""),ServerPassword=Password.FromPlain("")
                    });
                    System.Net.IPEndPoint? from=null;
                    if(listener.Receive(ref from).Length==0) return 5;
                    client.Disconnect();
                    Report("Loopback connection start OK");
                }finally{File.Delete(file);}
                Report("Opus + protected identity OK");
                return 0;
            }
            string? line=Console.ReadLine();
            if(line==null) return 0;
            using var start=JsonDocument.Parse(line);
            string Field(string key)=>start.RootElement.GetProperty(key).GetString()!;
            var folder=Directory.CreateDirectory(Path.Combine(Environment.GetFolderPath(
                Environment.SpecialFolder.LocalApplicationData),"TS3AudioShare"));
            var identity=Identity(Path.Combine(folder.FullName,"musie.identity"));
            using var connected=new ManualResetEventSlim();
            int ended=0;
            client.OnConnected+=(_,_)=>connected.Set();
            client.OnDisconnected+=(_,e)=>{
                Interlocked.Exchange(ref ended,1);
                Report("LEFT "+(e.Error?.Id.ToString()??e.ExitReason.ToString()));
                connected.Set();
            };
            client.Connect(new ConnectionDataFull {
                Identity=identity, Address=Field("address"),Username=Field("name"),
                VersionSign=VersionSign.VER_WIN_3_X_X,
                ServerPassword=Password.FromPlain(Field("password")),
                DefaultChannel=Field("path"),DefaultChannelPassword=Password.FromPlain(Field("cpw"))
            });
            if(!connected.Wait(12000) || ended!=0 || !client.Connected) return 4;
            Report($"ID {client.ClientId.Value} {identity.ClientUid.Value}");
            bool music=false, active=false, sending=false;
            void Silence(){
                if(sending && client.Connected) client.SendAudio(ReadOnlySpan<byte>.Empty,music?Codec.OpusMusic:Codec.OpusVoice);
                sending=false;
            }
            while(ended==0 && (line=Console.ReadLine())!=null){
                if(line=="stop") break;
                if(line=="pause"){Silence();active=false;continue;}
                if(line=="silence"){Silence();continue;}
                if(line.StartsWith("move ")){
                    Silence();active=false;
                    string[] fields=line.Split(' ',3);
                    var result=client.ClientMove(client.ClientId,new ChannelId(ulong.Parse(fields[1])),
                        Encoding.UTF8.GetString(Convert.FromBase64String(fields[2])));
                    if(!result.Ok) Report("MOVE "+result.Error.Id);
                    continue;
                }
                if(line=="stereo" || line=="mono"){music=line=="stereo";active=true;continue;}
                if(line.StartsWith("name ")){
                    var name=line.Substring(5);
                    _=Task.Run(()=>{
                        try{
                            var result=client.ChangeName(name);
                            Report(result.Ok?"NAME OK":$"NAME {(int)result.Error.Id} {result.Error.Id}");
                        }catch(Exception e){Report("NAME LOCAL "+e.GetType().Name);}
                    });
                    continue;
                }
                if(active && line.StartsWith("a ")){
                    var data=audio.Encode(Convert.FromBase64String(line.Substring(2)),music);
                    client.SendAudio(data,music?Codec.OpusMusic:Codec.OpusVoice);
                    sending=true;
                }
            }
            if(client.Connected){Silence();client.Disconnect();}
            return 0;
        }catch(Exception e){Report("ERROR "+e.GetType().Name);return 1;}
    }
}
